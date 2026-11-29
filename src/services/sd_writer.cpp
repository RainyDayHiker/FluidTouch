#include "services/sd_writer.h"
#include "services/sd_reader.h"
#include <esp_heap_caps.h>
#include <stdlib.h>
#include <string.h>

SdWriter::SdWriter(const char *path) {
    file = SD.open(path, FILE_WRITE);
    buffer = (uint8_t *)heap_caps_malloc(BUFFER, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

SdWriter::~SdWriter() {
    close();
    free(buffer);
}

bool SdWriter::flush() {
    if (!used) return true;
    if (file.write(buffer, used) != used) error = true;
    used = 0;
    SdReader::yieldNow();
    return !error;
}

bool SdWriter::write(const char *data, size_t length) {
    if (!ok() || closed) return false;
    total += length;
    while (length) {
        size_t n = BUFFER - used < length ? BUFFER - used : length;
        memcpy(buffer + used, data, n);
        used += n;
        data += n;
        length -= n;
        if (used == BUFFER && !flush()) return false;
    }
    return true;
}

bool SdWriter::close() {
    if (closed) return !error;
    closed = true;
    bool opened = file && buffer;
    if (opened) flush();
    if (file) file.close();
    if (!opened) error = true;
    return !error;
}
