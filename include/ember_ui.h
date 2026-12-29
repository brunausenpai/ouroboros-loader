#ifndef __EMBER_UI_H
#define __EMBER_UI_H

void emberUIEditGlobalSettings(void);
void emberUIEditGameSettings(const char *emberDir, const char *sep, int ownerMode, const char *gameFolder, const char *title);
void emberUIEditGameCheats(const char *emberDir, const char *sep, const char *gameFolder, const char *title);
int  emberUIPickDiscIfMulti(const char *emberDir, const char *sep, const char *gameFolder, const char *title,
                            char *outGameArg, size_t outSz);
void ouroborosRunBootUpdater(void);
void ouroborosCrtCalibrate(void);
int  emberUIDetectStatus(char *outSummary, size_t outSz);
int  ouroborosGetMc1FreeKB(void);

#endif
