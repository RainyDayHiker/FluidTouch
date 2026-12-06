#ifndef LRT_SETTINGS_BACKUP_H
#define LRT_SETTINGS_BACKUP_H

#include <stddef.h>

// Settings backup (specs/03-screens.md section 6.1, D121): every setting the new UI uses in one
// JSON file on the display SD, without the WiFi password. Main loop only; the file is small.
namespace SettingsBackup {

extern const char *const PATH;  // "/lrt/settings.json"

struct Info {
    bool present;        // a file is there
    bool ok;             // and it can be restored
    bool hasMachine;     // it holds a machine
    bool passwordKept;   // restoring keeps the stored WiFi password (the same network)
    char line[200];      // "Backup on the display SD: ...", "No backup ...", or why it can't be used
};

// Reads and checks the file
Info describe();

// Saves the stored settings to PATH. False with why in error.
bool backUp(char *error, size_t errorLen);

// Writes the file's values (only the keys that differ). False with why in error, having written
// nothing. The caller restarts the display afterwards.
bool restore(char *error, size_t errorLen);

}  // namespace SettingsBackup

#endif  // LRT_SETTINGS_BACKUP_H
