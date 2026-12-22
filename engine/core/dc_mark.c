/*
 * Compiled twice, as the first and the last piece of the game's variables in memory. Everything
 * between the two is copied before the first game and put back before each later one: old games
 * were written to run once and exit, and never reset what they changed.
 */
#define JOIN2(a, b) a##b
#define JOIN(a, b) JOIN2(a, b)
long long JOIN(dc_data_, DC_MARK)[2] __attribute__((section(".data"), aligned(64))) = { 1, 1 };
long long JOIN(dc_bss_, DC_MARK)[2] __attribute__((section(".bss"), aligned(64)));
