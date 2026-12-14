#ifndef MC_REFERENCE_H
#define MC_REFERENCE_H
enum { MC_PASS, MC_IGNORE, MC_STOP };
void mc_reset(void);
int mc_filter(int track, int on, int note, int cfg);
int mc_copy(int track, int cfg);
#endif
