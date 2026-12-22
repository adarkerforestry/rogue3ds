#ifndef DC_LIMIT_H
#define DC_LIMIT_H

/* The value, or the end of the range that it is beyond. */
static inline int limit(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

#endif
