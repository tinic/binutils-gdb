/* atof_generic.c - turn a string of digits into a Flonum
   Copyright (C) 1987-2026 Free Software Foundation, Inc.

   This file is part of GAS, the GNU Assembler.

   GAS is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3, or (at your option)
   any later version.

   GAS is distributed in the hope that it will be useful, but WITHOUT
   ANY WARRANTY; without even the implied warranty of MERCHANTABILITY
   or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public
   License for more details.

   You should have received a copy of the GNU General Public License
   along with GAS; see the file COPYING.  If not, write to the Free
   Software Foundation, 51 Franklin Street - Fifth Floor, Boston, MA
   02110-1301, USA.  */

#include "as.h"
#include "safe-ctype.h"
#include <limits.h>

#define ASSUME_DECIMAL_MARK_IS_DOT

/***********************************************************************\
 *									*
 *	Given a string of decimal digits , with optional decimal	*
 *	mark and optional decimal exponent (place value) of the		*
 *	lowest_order decimal digit: produce a floating point		*
 *	number. The number is 'generic' floating point: our		*
 *	caller will encode it for a specific machine architecture.	*
 *									*
 *	Assumptions							*
 *		uses base (radix) 2					*
 *		this machine uses 2's complement binary integers	*
 *		target flonums use "      "         "       "		*
 *		target flonums exponents fit in a long			*
 *									*
 \***********************************************************************/

/*

  Syntax:

  <flonum> ::= <optional-sign> <decimal-number> <optional-exponent>
  <optional-sign> ::= '+' | '-' | {empty}
  <decimal-number> ::= <integer>
  | <integer> <radix-character>
  | <integer> <radix-character> <integer>
  | <radix-character> <integer>

  <optional-exponent> ::= {empty}
  | <exponent-character> <optional-sign> <integer>

  <integer> ::= <digit> | <digit> <integer>
  <digit> ::= '0' | '1' | '2' | '3' | '4' | '5' | '6' | '7' | '8' | '9'
  <exponent-character> ::= {one character from "string_of_decimal_exponent_marks"}
  <radix-character> ::= {one character from "string_of_decimal_marks"}

  */

/* The position of the leading digit is limited to this.  Extended and
   quadruple precision reach 10**4932.  */
#define MAX_DECIMAL_EXPONENT 8191

/* Digits that can make a difference.  The middle of two quadruple
   precision numbers has at most 11564 digits, that of the other formats
   fewer.  */
#define MAX_DIGITS 11600

/* Enough littlenums for a number of N decimal digits.  */
#define LITTLENUMS_FOR_DIGITS(N) \
  ((N) * 3322ul / (1000 * LITTLENUM_NUMBER_OF_BITS) + 1)

/* Multiply the SIZE littlenums at NUMBER by FACTOR and add CARRY.  */

static void
multiply_add (LITTLENUM_TYPE *number, unsigned int size,
	      unsigned int factor, unsigned int carry)
{
  for (; size != 0; size--)
    {
      carry += *number * factor;
      *number++ = carry & LITTLENUM_MASK;
      carry >>= LITTLENUM_NUMBER_OF_BITS;
    }
  gas_assert (carry == 0);
}

/* Divide the SIZE littlenums at NUMBER by DIVISOR and return the
   remainder.  */

static unsigned int
divide (LITTLENUM_TYPE *number, unsigned int size, unsigned int divisor)
{
  unsigned int remainder = 0;

  while (size-- != 0)
    {
      remainder = remainder << LITTLENUM_NUMBER_OF_BITS | number[size];
      number[size] = remainder / divisor;
      remainder %= divisor;
    }
  return remainder;
}

int
atof_generic (/* return pointer to just AFTER number we read.  */
	      char **address_of_string_pointer,
	      /* At most one per number.  */
	      const char *string_of_decimal_marks,
	      const char *string_of_decimal_exponent_marks,
	      FLONUM_TYPE *address_of_generic_floating_point_number)
{
  int return_value = 0;		/* 0 means OK.  */
  char *first_digit;
  unsigned int number_of_digits_before_decimal;
  unsigned int number_of_digits_after_decimal;
  unsigned long decimal_exponent;
  unsigned int number_of_digits_available;
  char digits_sign_char;

  /*
   * Scan the input string, abstracting (1)digits (2)decimal mark (3) exponent.
   * It would be simpler to modify the string, but we don't; just to be nice
   * to caller.
   * We need to know how many digits we have, so we can allocate space for
   * the digits' value.
   */

  char *p;
  char c;
  int seen_significant_digit;

#ifdef ASSUME_DECIMAL_MARK_IS_DOT
  gas_assert (string_of_decimal_marks[0] == '.'
	  && string_of_decimal_marks[1] == 0);
#define IS_DECIMAL_MARK(c)	((c) == '.')
#else
#define IS_DECIMAL_MARK(c)	(0 != strchr (string_of_decimal_marks, (c)))
#endif

  first_digit = *address_of_string_pointer;
  c = *first_digit;

  if (c == '-' || c == '+')
    {
      digits_sign_char = c;
      first_digit++;
    }
  else
    digits_sign_char = '+';

  switch (first_digit[0])
    {
    case 's':
    case 'S':
    case 'q':
    case 'Q':
      if (!strncasecmp ("nan", first_digit + 1, 3))
	{
	  address_of_generic_floating_point_number->sign =
	    digits_sign_char == '+' ? TOUPPER (first_digit[0])
				    : TOLOWER (first_digit[0]);
	  address_of_generic_floating_point_number->exponent = 0;
	  address_of_generic_floating_point_number->leader =
	    address_of_generic_floating_point_number->low;
	  *address_of_string_pointer = first_digit + 4;
	  return 0;
	}
      break;

    case 'n':
    case 'N':
      if (!strncasecmp ("nan", first_digit, 3))
	{
	  address_of_generic_floating_point_number->sign =
	    digits_sign_char == '+' ? 0 : 'q';
	  address_of_generic_floating_point_number->exponent = 0;
	  address_of_generic_floating_point_number->leader =
	    address_of_generic_floating_point_number->low;
	  *address_of_string_pointer = first_digit + 3;
	  return 0;
	}
      break;

    case 'i':
    case 'I':
      if (!strncasecmp ("inf", first_digit, 3))
	{
	  address_of_generic_floating_point_number->sign =
	    digits_sign_char == '+' ? 'P' : 'N';
	  address_of_generic_floating_point_number->exponent = 0;
	  address_of_generic_floating_point_number->leader =
	    address_of_generic_floating_point_number->low;

	  first_digit += 3;
	  if (!strncasecmp ("inity", first_digit, 5))
	    first_digit += 5;

	  *address_of_string_pointer = first_digit;

	  return 0;
	}
      break;
    }

  number_of_digits_before_decimal = 0;
  number_of_digits_after_decimal = 0;
  decimal_exponent = 0;
  seen_significant_digit = 0;
  for (p = first_digit;
       (((c = *p) != '\0')
	&& (!c || !IS_DECIMAL_MARK (c))
	&& (!c || !strchr (string_of_decimal_exponent_marks, c)));
       p++)
    {
      if (ISDIGIT (c))
	{
	  if (seen_significant_digit || c > '0')
	    {
	      ++number_of_digits_before_decimal;
	      seen_significant_digit = 1;
	    }
	  else
	    {
	      first_digit++;
	    }
	}
      else
	{
	  break;		/* p -> char after pre-decimal digits.  */
	}
    }				/* For each digit before decimal mark.  */

#ifndef OLD_FLOAT_READS
  /* Ignore trailing 0's after the decimal point.  The original code here
     (ifdef'd out) does not do this, and numbers like
    	4.29496729600000000000e+09	(2**31)
     come out inexact for some reason related to length of the digit
     string.  */

  /* The case number_of_digits_before_decimal = 0 is handled for
     deleting zeros after decimal.  In this case the decimal mark and
     the first zero digits after decimal mark are skipped.  */
  seen_significant_digit = 0;
  unsigned long subtract_decimal_exponent = 0;

  if (c && IS_DECIMAL_MARK (c))
    {
      unsigned int zeros = 0;	/* Length of current string of zeros.  */

      if (number_of_digits_before_decimal == 0)
	/* Skip decimal mark.  */
	first_digit++;

      for (p++; (c = *p) && ISDIGIT (c); p++)
	{
	  if (c == '0')
	    {
	      if (number_of_digits_before_decimal == 0
		  && !seen_significant_digit)
		{
		  /* Skip '0' and the decimal mark.  */
		  first_digit++;
		  subtract_decimal_exponent--;
		}
	      else
		zeros++;
	    }
	  else
	    {
	      seen_significant_digit = 1;
	      number_of_digits_after_decimal += 1 + zeros;
	      zeros = 0;
	    }
	}
    }
#else
  if (c && IS_DECIMAL_MARK (c))
    {
      for (p++;
	   (((c = *p) != '\0')
	    && (!c || !strchr (string_of_decimal_exponent_marks, c)));
	   p++)
	{
	  if (ISDIGIT (c))
	    {
	      /* This may be retracted below.  */
	      number_of_digits_after_decimal++;

	      if ( /* seen_significant_digit || */ c > '0')
		{
		  seen_significant_digit = true;
		}
	    }
	  else
	    {
	      if (!seen_significant_digit)
		{
		  number_of_digits_after_decimal = 0;
		}
	      break;
	    }
	}			/* For each digit after decimal mark.  */
    }

  while (number_of_digits_after_decimal
	 && first_digit[number_of_digits_before_decimal
			+ number_of_digits_after_decimal] == '0')
    --number_of_digits_after_decimal;
#endif

  if (flag_m68k_mri)
    {
      while (c == '_')
	c = *++p;
    }
  if (c && strchr (string_of_decimal_exponent_marks, c))
    {
      char digits_exponent_sign_char;

      c = *++p;
      if (flag_m68k_mri)
	{
	  while (c == '_')
	    c = *++p;
	}
      if (c && strchr ("+-", c))
	{
	  digits_exponent_sign_char = c;
	  c = *++p;
	}
      else
	{
	  digits_exponent_sign_char = '+';
	}

      for (; (c); c = *++p)
	{
	  if (ISDIGIT (c))
	    {
	      if (decimal_exponent > LONG_MAX / 10
		  || (decimal_exponent == LONG_MAX / 10
		      && c > '0' + (LONG_MAX - LONG_MAX / 10 * 10)))
		return_value = ERROR_EXPONENT_OVERFLOW;
	      decimal_exponent = decimal_exponent * 10 + c - '0';
	    }
	  else
	    {
	      break;
	    }
	}

      if (digits_exponent_sign_char == '-')
	{
	  decimal_exponent = -decimal_exponent;
	}
    }

#ifndef OLD_FLOAT_READS
  /* Subtract_decimal_exponent != 0 when number_of_digits_before_decimal = 0
     and first digit after decimal is '0'.  */
  decimal_exponent += subtract_decimal_exponent;
#endif

  *address_of_string_pointer = p;

  number_of_digits_available =
    number_of_digits_before_decimal + number_of_digits_after_decimal;
  if (number_of_digits_available == 0)
    {
      address_of_generic_floating_point_number->exponent = 0;	/* Not strictly necessary */
      address_of_generic_floating_point_number->leader
	= -1 + address_of_generic_floating_point_number->low;
      address_of_generic_floating_point_number->sign = digits_sign_char;
      /* We have just concocted (+/-)0.0E0 */

    }
  else
    {
      /* The number is DIGITS * 10**EXPONENT.  Compute it exactly in
	 littlenums, then keep the highest ones that fit.  */
      unsigned int precision = (address_of_generic_floating_point_number->high
				- address_of_generic_floating_point_number->low
				+ 1);
      long exponent = decimal_exponent - number_of_digits_after_decimal;
      long magnitude = exponent + number_of_digits_available;
      unsigned long scale;
      unsigned int size, shift, count;
      LITTLENUM_TYPE *number;
      bool inexact = false;

      if (return_value != 0
	  || magnitude > MAX_DECIMAL_EXPONENT
	  || magnitude < -MAX_DECIMAL_EXPONENT)
	{
	  address_of_generic_floating_point_number->exponent = 0;
	  address_of_generic_floating_point_number->leader
	    = -1 + address_of_generic_floating_point_number->low;
	  address_of_generic_floating_point_number->sign = digits_sign_char;
	  return ERROR_EXPONENT_OVERFLOW;
	}

      count = number_of_digits_available;
      if (number_of_digits_available > MAX_DIGITS)
	{
	  exponent += number_of_digits_available - MAX_DIGITS;
	  number_of_digits_available = MAX_DIGITS;
	}

      /* For a negative exponent, start with as many littlenums below the
	 digits as the division takes away, and PRECISION more.  */
      scale = exponent < 0 ? -exponent : exponent;
      size = LITTLENUMS_FOR_DIGITS (number_of_digits_available);
      shift = 0;
      if (exponent < 0)
	shift = LITTLENUMS_FOR_DIGITS (scale) + precision;
      else
	size = LITTLENUMS_FOR_DIGITS (number_of_digits_available + scale);
      size += shift;
      number = xcalloc (size, sizeof (*number));

      for (p = first_digit; count != 0; p++)
	if (ISDIGIT (*p))
	  {
	    if (number_of_digits_available != 0)
	      {
		multiply_add (number + shift, size - shift, 10, *p - '0');
		number_of_digits_available--;
	      }
	    else if (*p != '0')
	      inexact = true;
	    count--;
	  }

      /* Dividing in steps gives the same quotient as dividing once, and
	 the number is exact if no step leaves a remainder.  */
      for (; scale != 0; scale -= count)
	{
	  static const unsigned int power[] = { 1, 10, 100, 1000, 10000 };

	  count = scale < 4 ? scale : 4;
	  if (exponent > 0)
	    multiply_add (number, size, power[count], 0);
	  else if (divide (number, size, power[count]) != 0)
	    inexact = true;
	}
      while (number[size - 1] == 0)
	size--;

      count = size < precision ? size : precision;
      memcpy (address_of_generic_floating_point_number->low,
	      number + size - count, count * sizeof (*number));
      address_of_generic_floating_point_number->leader
	= address_of_generic_floating_point_number->low + count - 1;
      address_of_generic_floating_point_number->exponent
	= (long) (size - count) - (long) shift;
      address_of_generic_floating_point_number->sign = digits_sign_char;

      /* Set the lowest bit if anything below it was cut off, to tell a
	 number just above the middle of two others from the middle.  */
      for (size -= count; size != 0 && !inexact; size--)
	inexact = number[size - 1] != 0;
      if (inexact)
	*address_of_generic_floating_point_number->low |= 1;

      free (number);
    }
  return return_value;
}

/* end of atof_generic.c */
