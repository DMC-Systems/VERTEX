// SPDX-License-Identifier: GPL-2.0-only
// Small homebrew that switches VERTEX on and off by renaming its override.
#include <switch.h>
#include <stdio.h>
#include <sys/stat.h>

static const char ON[] = "sdmc:/atmosphere/contents/0100000000001000/exefs.nsp";
static const char OFF[] = "sdmc:/atmosphere/contents/0100000000001000/exefs.nsp.vertex-off";
static const char COUNT[] = "sdmc:/vertex/state/failed_starts";
static const char REASON[] = "sdmc:/vertex/state/last_fallback.txt";

static bool there(const char *p) { struct stat s; return stat(p, &s) == 0; }

static void show(const char *note, bool german) {
    char reason[256] = "";
    FILE *f = fopen(REASON, "r");
    if (f) { if (!fgets(reason, sizeof reason, f)) reason[0] = 0; fclose(f); }
    consoleClear();
    printf("\n  VERTEX Recovery\n  ---------------\n\n");
    bool on = there(ON), off = there(OFF);
    if (german) {
        printf("  HOME-Menue-Ersatz: %s\n", on ? "aktiv" : off ? "abgeschaltet (Original-HOME-Menue)" : "nicht installiert");
        if (reason[0]) printf("  Letzte Abschaltung: %s\n", reason);
        printf("\n  A  %s\n  +  Beenden\n\n  Aenderungen gelten nach einem Neustart der Konsole.\n", on ? "VERTEX abschalten" : off ? "VERTEX einschalten" : "-");
    } else {
        printf("  HOME menu replacement: %s\n", on ? "active" : off ? "switched off (original HOME menu)" : "not installed");
        if (reason[0]) printf("  Last switch-off: %s\n", reason);
        printf("\n  A  %s\n  +  Exit\n\n  Changes apply after restarting the console.\n", on ? "Switch VERTEX off" : off ? "Switch VERTEX on" : "-");
    }
    if (note) printf("\n  %s\n", note);
}

int main(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);
    u64 code = 0;
    SetLanguage lang = SetLanguage_ENUS;
    if (R_SUCCEEDED(setInitialize())) { if (R_SUCCEEDED(setGetSystemLanguage(&code))) setMakeLanguage(code, &lang); setExit(); }
    bool german = lang == SetLanguage_DE;
    show(NULL, german);
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 k = padGetButtonsDown(&pad);
        if (k & HidNpadButton_Plus) break;
        if (k & HidNpadButton_A) {
            int rc = -1;
            // Never overwrites: exactly one of the two names may exist.
            if (there(ON) && !there(OFF)) rc = rename(ON, OFF);
            else if (there(OFF) && !there(ON)) { rc = rename(OFF, ON); FILE *f = fopen(COUNT, "w"); if (f) { fputs("0\n", f); fclose(f); } }
            fsdevCommitDevice("sdmc");
            show(rc == 0 ? (german ? "Erledigt. Bitte die Konsole neu starten." : "Done. Please restart the console.")
                         : (german ? "Nicht moeglich: Datei fehlt oder beide Varianten sind vorhanden." : "Not possible: file missing, or both variants exist."), german);
        }
        consoleUpdate(NULL);
    }
    consoleExit(NULL);
    return 0;
}
