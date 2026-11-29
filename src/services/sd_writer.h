#pragma once

#include "gcode/io.h"
#include <SD.h>
#include <stdint.h>

// The G-code library's ByteWriter onto a file on the display SD, with a buffer so the card sees
// few large writes (specs/13-transforms.md §6). Writes go through SdReader::yieldNow() like the
// reads (02 §7). close() flushes; false when any write failed.
class SdWriter final : public gcode::ByteWriter {
public:
    static const size_t BUFFER = 16384;

    // Creates (or empties) the file
    explicit SdWriter(const char *path);
    ~SdWriter();
    bool ok() const { return file && buffer && !error; }

    bool write(const char *data, size_t length) override;
    bool close();
    uint64_t written() const { return total; }

private:
    bool flush();
    File file;
    uint8_t *buffer = nullptr;
    size_t used = 0;
    uint64_t total = 0;
    bool error = false;
    bool closed = false;
};
