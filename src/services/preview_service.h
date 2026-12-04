#pragma once

#include "gcode/io.h"
#include "gcode/outline.h"
#include "services/file_service.h"
#include "services/job_notes.h"
#include "services/segment_list.h"
#include <stdint.h>

// The chosen job's preview data (specs/11-preview.md §2, part 5a): a Controller SD file is
// downloaded into the working folder /lrt/work/ on the display SD, then the job is analysed with
// the G-code library (with the outline, D75, D77), both on the worker task. A display SD file is
// analysed where it is (D82). The analysis packs the segments into the segment list (§3) for
// the drawing (part 5b). Nothing here blocks the main loop; the screens poll.
//
//   load() -> [WAITING_FOR_JOB] -> FETCHING -> ANALYSING -> READY | FAILED | CANCELLED
//   No display SD card: NO_CARD (no preview, D82).
class PreviewService {
public:
    enum State {
        NONE,             // no job chosen
        NO_CARD,          // no display SD: the job can be run, not previewed
        WAITING_FOR_JOB,  // a Controller SD file chosen during a cut: fetched when it ends
        FETCHING,
        ANALYSING,
        READY,
        FAILED,     // message() says why; retry() tries again
        CANCELLED,  // retry() starts again
    };

    // What the analysis found, copied out of the library's result. Positions in mm (inch
    // files converted); `inch` says which units the info line shows
    struct Summary {
        uint32_t lines;
        bool inch;            // the file's primary units
        bool hasExtents;
        double minX, maxX, minY, maxY;  // displayExtents, in the file's units
        bool outline;         // the Outline Check is there
        uint32_t fetchMs;     // 0 for a display SD file, or the working folder's copy
        uint64_t fileBytes;   // the analysed file's size
        uint32_t analyseMs;
        uint32_t arenaPeak;   // bytes

        // The info line and the drawing (specs/11-preview.md §4, §5)
        bool hasJob;  // jobExtents: what Fit shows
        double jobMinX, jobMaxX, jobMinY, jobMaxY;
        bool hasStock;  // the stock box
        double stockMinX, stockMaxX, stockMinY, stockMaxY;
        bool hasProbe;  // the probe point (fixedMoves, kind Probe)
        float probeX, probeY;
        bool hasZ;
        float zMin, zMax;
        char tools[48];  // "T1 T2", or empty
        int ops;         // enabled operations, -1 without a structure
        bool unitsAssumed, unitsMixed, skipped;
        uint8_t shownPercent;  // 100, or how much of the job the list holds
        uint32_t moves;
        double estimateSeconds;
        double estimateFeedSeconds;  // of which feeds and arcs (the feed override's part)
        bool estimateIncomplete;
        // Probes, homings and prompts in the file, and the info line's allowance for them (D101,
        // D102): the estimate above leaves them out
        uint32_t probes, homings, prompts;
        double allowanceSeconds;
    };

    // A file was chosen (JobService::choose): starts over for it
    static void load(FileService::Card card, const char *path, const char *name, int32_t size);
    // The running job's Controller SD file, during the cut (Run, D72, D94): `download` fetches
    // it now instead of waiting for the job to end; otherwise the working folder's copy, which
    // the caller found to be that size, is analysed without a download
    static void loadForRun(const char *path, const char *name, int32_t size, bool download);
    // A transform's step (specs/13-transforms.md §4): this display SD file is analysed for the
    // chosen job, under `name` (the name it is uploaded under, which Run matches)
    static void loadStep(const char *path, const char *name);
    // Back to a Controller SD job's own file: the working folder's copy, no download
    static void loadCopy(const char *path, const char *name, int32_t size);
    // Nothing chosen any more
    static void clear();
    static void cancel();
    static void retry();

    static State state();
    // 0..1 for the bar while FETCHING or ANALYSING
    static float progress();
    // FAILED: why, in a sentence
    static const char *message();
    static const Summary &summary();
    // READY: the packed segments; otherwise null
    static const SegmentList *segments();
    // READY: the file's messages and operations (D92); otherwise null
    static const JobNotes *notes();
    // The axis rates the estimate uses, and a count that moves on each time it is made again
    static SegmentList::Rates rates();
    static uint32_t estimateGeneration();
    // Moves on each time a job becomes READY: time to draw it (a new estimate doesn't move it)
    static uint32_t readyGeneration();
    // The file the preview is of (when READY, the one segments() holds): its path, name and
    // size (when the size wasn't known before, the analysed file's once READY)
    static const char *jobPath();
    static const char *jobName();
    static int32_t jobSize();

    // The worker task is running (fetch or analysis)
    static bool busy();
    // The library tests need the memory: drops the preview (CANCELLED), false while busy
    static bool releaseMemory();

    // The arena for a transform (13 §7): READY and idle, the arena below the outline's held
    // bytes. While lent, no analysis starts (a load waits for it) and the memory stays.
    static bool lendArena(gcode::Arena &out);
    static void returnArena();
    // The file the preview analysed (READY): a display SD path
    static const char *localPath();

    // The Outline Check the last analysis built (specs/14-outline.md §4), read where it is held
    // at the arena's top; only while READY and idle (NotSupported otherwise). Ok, Blocked (the
    // report blocks), or why there is none (OutOfMemory, Cancelled, ...)
    static gcode::Status outlineStatus();
    // Its report (CNC-Tools 13 §4); false without an outline
    static bool outlineReport(gcode::Report &out);
    // Its loops and summary
    static gcode::Status outlineLoops(gcode::OutlineResult &out);
    // On a worker task, with the arena lent (lendArena()): the outline's file (CNC-Tools 13 §3)
    static gcode::Status writeOutline(gcode::ByteWriter &writer, const char *sourceName, gcode::OutlineResult &out);

    // The working folder on the display SD, and the transforms' steps in it
    static const char *const WORK_FOLDER;
    static const char *const STEPS_FOLDER;
    // Empties the working folder (02 §5), making it if needed; only while not busy() (a new
    // job, specs/10-new-jobs.md §5)
    static bool clearWork();

    // Call from the main loop
    static void poll();

private:
    static void loadRequest(FileService::Card card, const char *path, const char *name, int32_t size, bool duringJob,
                            bool useCopy);
    static void start();
};
