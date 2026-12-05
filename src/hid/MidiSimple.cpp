#include "hid/MidiSimple.h"

namespace daisy
{
// De DMA moet in D2-SRAM schrijven (niet in DTCM): daarom hier, eenmalig, met DMA_BUFFER_MEM_SECTION.
uint8_t DMA_BUFFER_MEM_SECTION MidiSimple::dma_rx_buffer[MidiSimple::dma_rx_size];
} // namespace daisy
