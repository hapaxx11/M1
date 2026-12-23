/* See COPYING.txt for license details. */

#include <stdio.h>
#include <string.h>
#include "m1_float_format.h"

void m1_float_to_string(char *out_str, float in_val, uint8_t in_fraction)
{
    char fraction[5];
    char format[9];
    uint32_t integer;
    uint32_t scale = 1;

    if (in_val >= 1)
    {
        sprintf(out_str, "%lu", (unsigned long)in_val);
        integer = in_val;
        in_val -= integer;
    }
    else
        strcpy(out_str, "0");

    for (uint8_t i = 0; i < in_fraction; i++)
        scale *= 10;
    in_val *= scale;
    sprintf(format, ".%%0%dlu", in_fraction);
    sprintf(fraction, format, (unsigned long)in_val);

    strcat(out_str, (char *)fraction);
}
