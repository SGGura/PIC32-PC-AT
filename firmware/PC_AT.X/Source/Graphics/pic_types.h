/*
 * pic_types.h - short integer type names used by the display driver,
 * the graphics primitives and FatFs glue (BYTE, WORD, DWORD, ...).
 *
 * Written for this project; replaces the vendor header that used to
 * provide these names. Sizes are for PIC32 (XC32): int and long are
 * 32 bits.
 */
#ifndef PIC_TYPES_H
#define PIC_TYPES_H

typedef enum { FALSE = 0, TRUE } BOOL;

typedef void                VOID;

typedef signed int          INT;
typedef signed char         INT8;
typedef signed short int    INT16;
typedef signed long int     INT32;
typedef signed long long    INT64;

typedef unsigned int        UINT;
typedef unsigned char       UINT8;
typedef unsigned short int  UINT16;
typedef unsigned long int   UINT32;
typedef unsigned long long  UINT64;

typedef unsigned char       BYTE;		/* 8 bits */
typedef unsigned short int  WORD;		/* 16 bits */
typedef unsigned long       DWORD;		/* 32 bits */
typedef unsigned long long  QWORD;		/* 64 bits */

typedef signed char         CHAR;
typedef signed short int    SHORT;
typedef signed long         LONG;
typedef signed long long    LONGLONG;

/* a 16-bit value that can also be read as two bytes */
typedef union
{
	WORD Val;
	BYTE v[2];
} WORD_VAL;

/* a 32-bit value that can also be read as two 16-bit halves or four
 * bytes; w[1] is the upper half (little-endian) */
typedef union
{
	DWORD Val;
	WORD w[2];
	BYTE v[4];
} DWORD_VAL;

#endif
