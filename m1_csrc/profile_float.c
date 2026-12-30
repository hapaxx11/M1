/* See COPYING.txt for license details. */

#include "profile_float.h"

#include <ctype.h>
#include <math.h>
#include <stddef.h>

bool profile_float_parse(const char *text, float *out)
{
	const unsigned char *p = (const unsigned char *)text;
	bool negative = false;
	bool digits = false;
	bool nonzero = false;
	float value = 0.0f;
	float scale = 0.1f;
	int exponent = 0;
	int exponent_sign = 1;

	if (text == NULL || out == NULL)
		return false;
	while (isspace(*p))
		p++;
	if (*p == '-' || *p == '+') {
		negative = *p == '-';
		p++;
	}
	while (isdigit(*p)) {
		digits = true;
		nonzero |= *p != '0';
		value = value * 10.0f + (float)(*p++ - '0');
	}
	if (*p == '.') {
		p++;
		while (isdigit(*p)) {
			digits = true;
			nonzero |= *p != '0';
			value += (float)(*p++ - '0') * scale;
			scale *= 0.1f;
		}
	}
	if (!digits)
		return false;
	if (*p == 'e' || *p == 'E') {
		p++;
		if (*p == '-' || *p == '+') {
			exponent_sign = *p == '-' ? -1 : 1;
			p++;
		}
		if (!isdigit(*p))
			return false;
		while (isdigit(*p)) {
			if (exponent > 100)
				return false;
			exponent = exponent * 10 + (*p++ - '0');
		}
	}
	if (*p != '\0' || exponent > 100)
		return false;
	while (exponent-- > 0)
		value = exponent_sign > 0 ? value * 10.0f : value * 0.1f;
	if (negative)
		value = -value;
	if (!isfinite(value) || (value == 0.0f && nonzero && exponent_sign < 0 && scale < 1e-20f))
		return false;
	*out = truncf(value * 1000.0f) / 1000.0f;
	return true;
}
