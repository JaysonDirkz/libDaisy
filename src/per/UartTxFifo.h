#ifndef DSY_UART_TX_FIFO_H
#define DSY_UART_TX_FIFO_H

#include <string.h>
#include "per/uart.h"

namespace daisy {

/** Verzend-FIFO voor een UartHandler: fill() zet bytes in de buffer, write() verstuurt er een per aanroep (blocking, 1 ms timeout).
 *  Een plek blijft altijd vrij om vol en leeg uit elkaar te houden: er passen buffer_size - 1 bytes in. */
struct UartTxFifo {
    enum class Result {
        OK,
        FINISHED,
        WRITING,
        BUSY,
        OUT_OF_TX_MEMORY
    };

    UartHandler* uart_handler_ptr;
    uint8_t* tx_fifo;
    size_t fifo_length;

    uint32_t write_index;
    uint32_t read_index;

    UartTxFifo() :
        uart_handler_ptr(nullptr),
        tx_fifo(nullptr),
        fifo_length(0),
        write_index(0),
        read_index(0)
    {
    }
    ~UartTxFifo(){}

    void Init(UartHandler* uart_handle, uint8_t* buffer, size_t buffer_size) {
        uart_handler_ptr = uart_handle;
        tx_fifo = buffer;
        fifo_length = buffer_size;
        write_index = 0;
        read_index = 0;
        memset(tx_fifo, 0, fifo_length);
    }

    Result write() {
        if (read_index == write_index)
            return Result::FINISHED;

        if ( uart_handler_ptr->BlockingTransmit(&tx_fifo[read_index], 1, 1) == UartHandler::Result::OK ) {
            read_index = next(read_index);
            return Result::WRITING;
        } else
            return Result::BUSY;
    }

    Result fill(uint8_t* data, uint32_t length) {
        // vrije plekken 1..fifo_length (fifo_length = leeg); er moet er een vrij blijven
        uint32_t free_memory = (read_index + fifo_length - write_index - 1) % fifo_length + 1;
        if (length >= free_memory)
            return Result::OUT_OF_TX_MEMORY;

        for (uint32_t n = 0; n < length; ++n) {
            tx_fifo[write_index] = data[n];
            write_index = next(write_index);
        }
        return Result::OK;
    }

  private:
    uint32_t next(uint32_t index) const { return index + 1 >= fifo_length ? 0 : index + 1; }
};

}

#endif
