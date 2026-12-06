#pragma once

#include "services/file_service.h"
#include <stdint.h>

// The OneDrive inbox (specs/05-file-workflow.md §7, D115, D119): the app's own OneDrive folder,
// `OneDrive\Apps\LowRider Touch`. Signs in with a code entered on a phone (the device
// authorization grant), keeps the refresh token in NVS, lists the folder newest first,
// downloads a file into the working folder and chooses it (as a new job is, with "OneDrive" for
// its source), deletes a file. One request at a time, on a worker task on core 0; the screens poll.
class OneDriveService {
public:
    enum Auth { SIGNED_OUT, SIGNING_IN, SIGNED_IN };
    enum ListState { LIST_IDLE, LIST_LOADING, LIST_READY, LIST_FAILED };

    static const int MAX_ENTRIES = 200;
    static const int ID_LEN = 64;

    struct Entry {
        char name[FileService::NAME_LEN];
        int32_t size;
        int32_t age;  // seconds since it was saved, by Microsoft's clock; -1 if unknown
        char id[ID_LEN];
    };

    // The file line's source for a file from here (§7)
    static const char *const SOURCE;

    // Why nothing can be asked of OneDrive now (no WiFi, a request running), or nullptr
    static const char *reason();
    static bool busy();

    // --- Sign-in ------------------------------------------------------------------------------
    static Auth auth();
    // Asks for a code and waits for it to be entered (SIGNING_IN); then SIGNED_IN and a listing
    static bool signIn();
    static void cancelSignIn();
    // The code and where to enter it, once Microsoft has given them (else empty)
    static const char *userCode();
    static const char *verifyUri();
    // Why the last sign-in failed, or why the display is signed out ("The sign-in has expired..."),
    // or empty
    static const char *signInError();
    // Forgets the refresh token (Settings, §7)
    static void signOut();

    // --- The list -----------------------------------------------------------------------------
    static bool list();
    static ListState listState();
    static const char *listError();
    static int count();
    static const Entry &entry(int i);
    static bool truncated();
    // Moves on when a listing ends (ready or failed) or the sign-in changes
    static uint32_t listGeneration();

    // --- Download and delete ------------------------------------------------------------------
    // Downloads entry i into the working folder, then chooses it (JobService::chooseNew)
    static bool download(int i);
    static bool downloading();
    static const char *downloadName();
    static float downloadProgress();  // 0..1
    // A message for the screen once (a download or delete that failed), else nullptr
    static const char *takeNotice();
    // Deletes entry i in OneDrive (it goes to OneDrive's recycle bin), then lists again
    static bool remove(int i);

    // Call from the main loop
    static void poll();

private:
    enum Op { OP_NONE, OP_SIGN_IN, OP_LIST, OP_DOWNLOAD, OP_DELETE };
    static bool begin(Op op);
    static void task(void *);
    static void run();
    static bool ensureAccess();
    static bool doSignIn();
    static void doList();
    static void doDownload();
    static void doDelete();
};
