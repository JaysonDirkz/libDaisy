// MIDI on the DXC Mother board (daisy_dxc_mother.h), with hid/MidiSimple.h
//
// Eight simple voices: MIDI channel 1..8 plays a sine on DXC Mother output 1..8.
//   note on/off   pitch and level (last note wins)
//   CC 7          volume of that channel
//   CC 120, 123   all sound off, all notes off
//
// MIDI thru: everything that comes in goes to MIDI out, also clock and sysex
// (up to 255 bytes).
//
// Wiring: UART5, 31250 baud. MIDI out (TX) D6, MIDI in (RX) D5.
//
// The Seed codec passes its inputs straight through.
//
// LED: fast blink = no codec answers, slow blink = codecs connected
#include "daisy_dxc_mother.h"
#include "hid/MidiSimple.h"
#include <math.h>

using namespace daisy;

DaisyDxcMother hw;
MidiSimple     midi;

struct Voice
{
    // Written by the main loop, read by the audio callback
    volatile float increment = 0.f; // turns per sample
    volatile float level     = 0.f; // from the velocity, 0 = note off
    volatile float volume    = 1.f; // CC 7

    int note = -1; // the note that sounds, -1 = none (main loop only)

    // Audio callback only
    float phase = 0.f, gain = 0.f;
};
Voice voices[DaisyDxcMother::DXC_CHANNELS];

void AudioCallback(AudioHandle::InputBuffer  in,
                   AudioHandle::OutputBuffer out,
                   size_t                    size)
{
    // Seed codec: straight through
    for(size_t ch = 0; ch < hw.SEED_CHANNELS; ch++)
        for(size_t i = 0; i < size; i++)
            out[ch][i] = in[ch][i];

    // DXC Mother: one voice per output
    for(size_t ch = 0; ch < hw.DXC_CHANNELS; ch++)
    {
        Voice&      v         = voices[ch];
        float*      o         = out[hw.SEED_CHANNELS + ch];
        const float increment = v.increment;
        const float target    = 0.5f * v.level * v.volume;
        for(size_t i = 0; i < size; i++)
        {
            v.gain += (target - v.gain) * 0.004f; // ~5 ms: no clicks
            v.phase += increment;
            if(v.phase >= 1.f)
                v.phase -= 1.f;
            o[i] = v.gain * sinf(v.phase * 6.2831853f);
        }
    }
}

// Called from the UART interrupt: hands the received bytes to MidiSimple
void MidiReceive(uint8_t*            data,
                 size_t              size,
                 void*               context,
                 UartHandler::Result result)
{
    if(result == UartHandler::Result::OK)
        static_cast<MidiSimple::RingBuffer_t*>(context)->Overwrite(data, size);
}

void HandleMidi(MidiSimple::Received& m)
{
    using Type = MidiSimple::Type;

    // MIDI thru. Realtime bytes (clock, start, stop...) are not in m.data: they
    // may arrive in the middle of another message.
    if(m.type >= Type::ClockTick)
    {
        midi.sendSystem(m.type);
        return;
    }
    midi.send(m.data, m.sys_ex_end_index + 1); // index of the last byte

    // Received channels count from 0 (sendChannel() counts from 1)
    if(m.type >= Type::SysExStart || m.channel >= hw.DXC_CHANNELS)
        return;
    Voice& v = voices[m.channel];

    const bool note_on = m.type == Type::NoteOn && m.data_2 > 0;
    if(note_on)
    {
        const float hz = 440.f * powf(2.f, (m.data_1 - 69) / 12.f);
        v.increment    = hz / hw.seed.AudioSampleRate();
        v.level        = m.data_2 / 127.f;
        v.note         = m.data_1;
    }
    else if(m.type == Type::NoteOff || m.type == Type::NoteOn)
    {
        // Note on with velocity 0 is a note off too
        if(v.note == m.data_1)
        {
            v.level = 0.f;
            v.note  = -1;
        }
    }
    else if(m.type == Type::ControlChange)
    {
        if(m.data_1 == 7)
            v.volume = m.data_2 / 127.f;
        else if(m.data_1 == 120 || m.data_1 == 123)
        {
            v.level = 0.f;
            v.note  = -1;
        }
    }
}

int main(void)
{
    hw.Init(); // Seed, SAI2 (TDM) and the I2C bus
    hw.SetAudioBlockSize(48);

    MidiSimple::Config config;
    config.periph = MidiSimple::Config::Peripheral::UART_5;
    config.tx     = seed::D6;
    config.rx     = seed::D5;
    midi.Init(config, MidiReceive);

    hw.StartAudio(AudioCallback); // starts audio, then writes the codec registers

    while(1)
    {
        const uint32_t now = System::GetNow();

        // Handles one received message and sends one waiting byte per call
        if(midi.process() == MidiSimple::RxResult::OK)
            HandleMidi(midi.received);

        // Follow the supply of the codec boards
        hw.PollCodecs(now);

        hw.seed.SetLed(hw.codecs_on ? now % 1000 < 500 : now % 200 < 100);
    }
}
