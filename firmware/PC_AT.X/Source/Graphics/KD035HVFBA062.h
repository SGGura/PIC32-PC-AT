#ifndef _CUSTOM_DISPLAY_DRIVER_H
#define _CUSTOM_DISPLAY_DRIVER_H


#include <xc.h>
#include <stdbool.h>
#include <pic_types.h>

/* Specify an extension for GCC based compilers */
#if defined(__GNUC__)
#define __EXTENSION __extension__
#else
#define __EXTENSION
#endif

#if !defined(__PACKED)
    #define __PACKED
#endif

// Definitions for reset pin: TFT_RESET is on RA7 (digital-only pin).
// RG6 was used here by mistake; RG6 is a row of the built-in key matrix.
#define RST_TRIS_BIT    {TRISAbits.TRISA7 = 0;}
#define RST_LAT_BIT     LATAbits.LATA7


// Definitions for BL pin
#define BL_TRIS_BIT   {TRISDbits.TRISD13 = 0;}
#define BL_LAT_BIT  LATDbits.LATD13


#define Put_Color(c) {*TFT_Data = c >> 8; *TFT_Data = c;}


#define SCREEN_HOR_SIZE     480
#define SCREEN_VER_SIZE     320

#define READ_ID                          0x04
#define EXIT_SLEEP_MODE          	0x11
#define SET_DISPLAY_OFF          	0x28
#define SET_DISPLAY_ON           	0x29
#define SET_COLUMN_ADDRESS       	0x2A
#define SET_PAGE_ADDRESS         	0x2B
#define WRITE_MEMORY_START       	0x2C
#define READ_MEMORY_START        	0x2E
#define SET_TEAR_ON              	0x35
#define SET_ADDRESS_MODE         	0x36
#define SET_PIXEL_FORMAT         	0x3A
#define WRITE_MEMORY_CONTINUE    	0x3C
#define READ_MEMORY_CONTINUE     	0x3E
#define SET_INTERNAL_OSCILLATOR   	0xB0
#define SET_POWER_CONTROL         	0xB1
#define SET_DISPLAY_MODE          	0xB4
#define SET_VCOM_VOLTAGE         	0xB6
#define ENABLE_EXTENSION_COMMAND 	0xB9
#define SET_PANEL_DRIVING        	0xC0    // not documented!
#define SET_PANEL_CHARACTERISTIC  	0xCC
#define SET_GAMMA_CURVE           	0xE0

#define INVON 				0x21
#define INVOFF				0x20
#define DISPLAYOFF			0x28
#define DISPLAYON			0x29

#define GetMaxX() (SCREEN_HOR_SIZE-1)
#define GetMaxY() (SCREEN_VER_SIZE-1)

#define SetColor(color) _color.Val = color;
#define GetColor() _color.Val

extern WORD_VAL _color;

#define RGB565CONVERT(red, green, blue) (unsigned short) (((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3))
#define RGB332CONVERT(red, green, blue) (unsigned char) ((red & 0xE0) | ((green & 0xE0) >> 3) | (blue >> 6))

#define TRANSPARENT         RGB565CONVERT(21,    21,    0)    // Прозрачный цвет
#define BLACK               RGB565CONVERT(0,    0,      0)
#define BRIGHTBLUE          RGB565CONVERT(0,    0,      255)
#define BRIGHTGREEN         RGB565CONVERT(0,    255,    0)
#define BRIGHTCYAN          RGB565CONVERT(0,    255,    255)
#define BRIGHTRED           RGB565CONVERT(255,  0,      0)
#define BRIGHTMAGENTA       RGB565CONVERT(255,  0,      255)
#define BRIGHTYELLOW        RGB565CONVERT(255,  255,    0)
#define BLUE                RGB565CONVERT(0,    0,      128)
#define GREEN               RGB565CONVERT(0,    128,    0)
#define CYAN                RGB565CONVERT(0,    128,    128)
#define RED                 RGB565CONVERT(128,  0,      0)
#define MAGENTA             RGB565CONVERT(128,  0,      128)
#define BROWN               RGB565CONVERT(255,  128,    0)
#define LIGHTGRAY           RGB565CONVERT(128,  128,    128)
#define DARKGRAY            RGB565CONVERT(64,   64,     64)
#define LIGHTBLUE           RGB565CONVERT(128,  128,    255)
#define LIGHTGREEN          RGB565CONVERT(128,  255,    128)
#define LIGHTCYAN           RGB565CONVERT(128,  255,    255)
#define LIGHTRED            RGB565CONVERT(255,  128,    128)
#define LIGHTMAGENTA        RGB565CONVERT(255,  128,    255)
#define YELLOW              RGB565CONVERT(255,  255,    128)
#define WHITE               RGB565CONVERT(255,  255,    255)
#define ORANGE		    RGB565CONVERT(255, 	165,	0)

#define GRAY0       	    RGB565CONVERT(224,  224,    224)
#define GRAY1         	    RGB565CONVERT(192,  192,    192)
#define GRAY2               RGB565CONVERT(160,  160,    160)
#define GRAY3               RGB565CONVERT(128,  128,    128)
#define GRAY4               RGB565CONVERT(96,   96,     96)
#define GRAY5               RGB565CONVERT(64,   64,     64)
#define GRAY6	            RGB565CONVERT(32,   32,     32)
#define GRAY7	            RGB565CONVERT(222,  222,    221)

#define RGB565_to_RGB332(color) (unsigned char) (((color & 0b1110000000000000) >> 8) | ((color & 0b0000011100000000) >> 5) | (color & 0b0000000000011000  >> 3))


#define GRAPHICS_LIBRARY_VERSION        0x0306

#define MAX_FILE_MEDIA      25
#define FIRST_SYMBOL        'A'
typedef enum
{
    FLASH   = 0,            // internal flash
    EXTERNAL= 1,            // external memory
    RAM		= 2,			// RAM
    VIDEOBUF= 3             // video buffer
} TYPE_MEMORY;

typedef struct
{
    TYPE_MEMORY     type;       // must be EXTERNAL
    unsigned short  ID;         // memory ID
    unsigned long   address;    // bitmap or font image address
} EXTDATA;

typedef struct
{
    TYPE_MEMORY type;       // must be FLASH
    const char  *address;   // font image address
} FONT_FLASH;

#define FLASH_BYTE const char

typedef struct
{
    TYPE_MEMORY type;       // must be FLASH
    const char  *address;   // font image address
} IMAGE_FLASH;


typedef struct
{
    unsigned char name[10];
    EXTDATA       *pic;
//    int pos;
} __attribute__((packed)) EXTDATA_NEW;

extern short   _cursorX;
extern short   _cursorY;

#define MoveTo(x, y) \
    _cursorX = x;        \
    _cursorY = y;

#define FONT_EXTERNAL   EXTDATA
#define BITMAP_EXTERNAL EXTDATA
#define IMAGE_EXTERNAL      BITMAP_EXTERNAL
#define EXTERNAL            0x0001
#define IMAGE_MBITMAP       0x0000
#define COMP_NONE           0x0000
#define IMAGE_JPEG          0x0000
#define FLASH_WORD  const WORD

void Write_Command (unsigned char);
void Write_Data (unsigned char);
unsigned char   Read_Data (void);
void Command_Write (unsigned char, unsigned char);
void InitTFT(void);
void PutPixel(short x, short y);

void Set_BackLight(short light);
void SetFrame(unsigned short x1, unsigned short y1, unsigned short x2, unsigned short y2);
int Bar(short left, short top, short right, short bottom);
void ClearTFT(void);
void Wait_End_DMA(void);
void OutChar(char ch, bool invers);
void View_Screen(unsigned char *screen, unsigned char *cursor);
void PutSymToDisplay(int addr, unsigned char Sym, bool invers);
void TFT_Render_Scanline(int scanline_y, uint8_t *vram_ptr, uint8_t *cursor_ptr, const uint8_t *font_base, char en_cursor, int cols);
#endif // _CUSTOM_DISPLAY_DRIVER_H

