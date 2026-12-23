#include <p32xxxx.h>
#include <xc.h>
#include <string.h>
#include "KD035HVFBA062.h"
#include "../Board.h"
#include "../Timer.h"
#include "../UART.h"
#include "../EBI/EBI.h"

#include <pic_types.h>

/* Stub 8x8 font (256 glyphs): the TFT text font is not used in PC_XT */
static const char stub_font_bits[256 * 8];
const IMAGE_FLASH font =
{
	FLASH,
	stub_font_bits
};


#define ORIENT_HOR  0
#define ORIENT_VER  1

WORD_VAL    _color;
// Font orientation
char _fontOrientation = ORIENT_VER;

// === ИЗМЕНЕНИЕ: Начальная позиция курсора для ширины 480 ===
short   _cursorX = 479; 
short   _cursorY = 0;
void    *_font;

#define GetY()  _cursorY
#define GetX()  _cursorX


#define KVA_TO_PA(v)     ((unsigned long)(v) & 0x1fffffff)

void Write_Command(unsigned char data)
{
	*TFT_Command = data;
}

void Write_Data(unsigned char data)
{
	*TFT_Data = data;
}

const unsigned char lght[10] = {3,6,9,12,15,18,21,24,27,32};

void Set_BackLight(short light)
{
	if(light > 9) light = 9;
	light = lght[light];
    light = 32-light;
	BL_LAT_BIT  = 0;
	DelayMs(3);
	BL_LAT_BIT  = 1;
	DelayUs(250);

	while(light)
	{
		BL_LAT_BIT  = 0;
		DelayUs(50);
		BL_LAT_BIT  = 1;
		DelayUs(50);
		--light;
	}
}
//******************************************************************************
void Command_Write(unsigned char command,unsigned char data)
{
    Write_Command(command);
    Write_Data(data);
}
// check the transfer completion result
//******************************************************************************
void InitTFT(void)
{
    TFT_Data = (unsigned char *)((unsigned int *)ADR_TFT_DATA);
	TFT_Command = (unsigned char *)((unsigned int *)ADR_TFT_COMMAND);
	
	RST_TRIS_BIT;
	RST_LAT_BIT = 1;
	
	BL_TRIS_BIT;
	BL_LAT_BIT  = 0;

	DelayMs(250);

	RST_LAT_BIT = 0;
	DelayMs(250);
	RST_LAT_BIT = 1;
	DelayMs(250);

    Write_Command(0xC0); 
    Write_Data(0x17); 
    Write_Data(0x17); 

    Write_Command(0xC1); 
    Write_Data(0x44); 

    Write_Command(0xC5); 
    Write_Data(0x00); 
    Write_Data(0x35);// 
    Write_Data(0x80); 

    // === ИЗМЕНЕНИЕ: Режим LANDSCAPE (480x320) ===
    // 0x36 - Memory Access Control
    // 0xE8 = MY(1)|MX(1)|MV(1)|ML(0)|BGR(1)|MH(0)
    // MV=1 меняет местами оси X и Y (ландшафт)
    // MX=1, MY=1 нужны для правильной ориентации (верх-низ, лево-право)
    // Если изображение перевернуто, попробуйте 0x28, 0x48 или 0x88
    Write_Command(0x36); 
    Write_Data(0x68); 

    Write_Command(0x3A); //Interface Mode Control
    Write_Data(0x55);

    Write_Command(0xB1);   //Frame rate 60HZ  
    Write_Data(0xA0); 

    Write_Command(0xB4); 
    Write_Data(0x02); 

    Write_Command(0xE9); 
    Write_Data(0x00);

    Write_Command(0XF7);    
    Write_Data(0xA9); 
    Write_Data(0x51); 
    Write_Data(0x2C); 
    Write_Data(0x82);

    Write_Command(0xE0); 
    Write_Data(0x01); 
    Write_Data(0x13); 
    Write_Data(0x1E); 
    Write_Data(0x00); 
    Write_Data(0x0D); 
    Write_Data(0x03); 
    Write_Data(0x3D); 
    Write_Data(0x55); 
    Write_Data(0x4F); 
    Write_Data(0x06); 
    Write_Data(0x10); 
    Write_Data(0x0B); 
    Write_Data(0x2C); 
    Write_Data(0x32); 
    Write_Data(0x0F);  

    Write_Command(0xE1); 
    Write_Data(0x08); 
    Write_Data(0x10); 
    Write_Data(0x15); 
    Write_Data(0x03); 
    Write_Data(0x0E); 
    Write_Data(0x03); 
    Write_Data(0x32); 
    Write_Data(0x34); 
    Write_Data(0x44); 
    Write_Data(0x07); 
    Write_Data(0x10); 
    Write_Data(0x0E); 
    Write_Data(0x23);
    Write_Data(0x2E); 
    Write_Data(0x0F); 
    //**********set rgb interface mode******************
    Write_Command(0xB6); 
    Write_Data(0x00); //30 set rgb
    Write_Data(0x22); //GS,SS 02Ј¬42Ј¬62
    Write_Data(0x3B);
    Write_Command(0x2A); //Frame rate control
    Write_Data(0x00);
    Write_Data(0x00);
    Write_Data(0x01);
    Write_Data(0x3F);

    Write_Command(0x2B); //Display function control
    Write_Data(0x00);
    Write_Data(0x00);
    Write_Data(0x01);
    Write_Data(0xDF);

    Write_Command(0x21);

    Write_Command(0x11);
    DelayMs(120);
    Write_Command(0x29); //display on
	SetColor(BLACK);
	ClearTFT();
	Set_BackLight(9);
   // GetTFT_ID();
     PutS_UART("Init TFT KD035HVFBA062 (480x320) ........OK\r\n");
}
//******************************************************************************
inline void SetFrame(unsigned short x1, unsigned short y1, unsigned short x2, unsigned short y2)
{
	Write_Command(SET_COLUMN_ADDRESS);
	Write_Data(x1 >> 8);
	Write_Data(x1);
	Write_Data(x2 >> 8);
	Write_Data(x2);
	
	Write_Command(SET_PAGE_ADDRESS);
	Write_Data(y1 >> 8);
	Write_Data(y1);
	Write_Data(y2 >>8);
	Write_Data(y2);
}
//*************************
void ClearTFT(void)
{
	Bar(0,0,GetMaxX(), GetMaxY());
}
//******************************************************************************
int Bar(short left, short top, short right, short bottom)
{
	SetFrame(left, top, right, bottom);
	Write_Command(WRITE_MEMORY_START);
	for(int y=top; y<bottom+1; y++)
	{
		for(int x=left; x<right+1; x++)
		{
			Put_Color(_color.Val);
		}
	}
}
//******************************************************************************
void PutPixel(short x, short y)
{
	SetFrame(x,y, x,y);
	Write_Command(WRITE_MEMORY_START);
	Put_Color(_color.Val);
}
//************************************************
inline void OutChar(char ch, bool invers)
{
    int	_fontHeight = 8; 
	int chWidth = 6;
    short  xCnt, yCnt, x = 0, y;
    unsigned char  temp = 0, mask;
    
	char *pChImage = (char *)(font.address +  ((unsigned int)ch * _fontHeight));
	
	y = GetX();
    for(yCnt = 0; yCnt < _fontHeight; yCnt++)
    {
	    x = GetY();
        mask = 0;
		SetFrame(y,x, y,x+chWidth);
		Write_Command(WRITE_MEMORY_START);
        for(xCnt = 0; xCnt < chWidth; xCnt++)
        {
            if(mask == 0)
            {
                temp = *pChImage++;
                mask = 0x20;
            }
                
			if(temp & mask) _color.Val = BLACK;  
			else			_color.Val = WHITE;
			
			if(invers) _color.Val = ~_color.Val;
			
			Put_Color(_color.Val);

            ++x;
            mask >>= 1;
		}
        y--;
	}
    _cursorY = x;
}
//*******************************
void View_Screen(unsigned char *screen, unsigned char *cursor)
{
	int counter = 0;
	
	_cursorY = 0;
	_cursorX = 479; // ИЗМЕНЕНИЕ: Ширина 480
	for(int y = 0;y<32;++y)
	{
		for(int x = 0;x<64;++x)
		{
			OutChar(screen[counter], cursor[counter]);
			++counter;
		}
		_cursorX -= 8;
		_cursorY = 0;
	}
}

//******************************************************************************
// Оптимизированный рендеринг строки Микро-80 (Scanline) через EBI
// С ПОДДЕРЖКОЙ КУРСОРА (ADR_CURSOR)
//******************************************************************************

// Макросы для цветов (старший/младший байт)
#define bg_hi  ((unsigned char)(BLACK >> 8))
#define bg_lo  ((unsigned char)(BLACK))
#define fg_hi  ((unsigned char)(BRIGHTGREEN >> 8))
#define fg_lo  ((unsigned char)(BRIGHTGREEN))

// Добавлен аргумент cursor_ptr
void TFT_Render_Scanline(int scanline_y, uint8_t *vram_ptr, uint8_t *cursor_ptr, const uint8_t *font_base, char en_cursor, int cols)
{
	int x0, x1;
	int row_h = (cols >= 80) ? 10 : 8;	/* CP/M: +2 px между строками */
	int font_line = scanline_y % row_h;	/* до сдвига Y */
	int y;
	int col;

	if (cols >= 80)
	{
		y = scanline_y + 35;	/* 25 * 10 = 250 → центр в 320 */
		x0 = 0;
		x1 = 479;
	}
	else
	{
		y = scanline_y + 32;
		x0 = 24;
		x1 = 408;
	}
	SetFrame(x0, y, x1, y);
	Write_Command(WRITE_MEMORY_START);

	for (col = 0; col < cols; col++)
	{
		unsigned char code = *vram_ptr++;
		unsigned char curs = *cursor_ptr++;
		unsigned char pixels;

		if (font_line >= 8)
		{
			pixels = 0;	/* межстрочный зазор — только фон */
		}
		else
		{
			pixels = ~(font_base[(code << 3) + font_line]);
			/* Attr E000: 01h = reverse; bit7 (80h/FFh) = cursor */
			if (curs == 0x01)
				pixels = (unsigned char)~pixels;
			else if (en_cursor != 0 && (curs & 0x80))
				pixels = (unsigned char)~pixels;
		}

		if (pixels & 0x20) { *TFT_Data = fg_hi; *TFT_Data = fg_lo; }
		else               { *TFT_Data = bg_hi; *TFT_Data = bg_lo; }

		if (pixels & 0x10) { *TFT_Data = fg_hi; *TFT_Data = fg_lo; }
		else               { *TFT_Data = bg_hi; *TFT_Data = bg_lo; }

		if (pixels & 0x08) { *TFT_Data = fg_hi; *TFT_Data = fg_lo; }
		else               { *TFT_Data = bg_hi; *TFT_Data = bg_lo; }

		if (pixels & 0x04) { *TFT_Data = fg_hi; *TFT_Data = fg_lo; }
		else               { *TFT_Data = bg_hi; *TFT_Data = bg_lo; }

		if (pixels & 0x02) { *TFT_Data = fg_hi; *TFT_Data = fg_lo; }
		else               { *TFT_Data = bg_hi; *TFT_Data = bg_lo; }

		if (pixels & 0x01) { *TFT_Data = fg_hi; *TFT_Data = fg_lo; }
		else               { *TFT_Data = bg_hi; *TFT_Data = bg_lo; }
	}
}
//**************************************************************************
void PutImage16BPP(SHORT left, SHORT top, FLASH_BYTE *bitmap, BYTE stretch)
{
	register FLASH_WORD *flashAddress;
    register FLASH_WORD *tempFlashAddress;
    WORD                sizeX, sizeY;
    register WORD       x, y;
    WORD                xc, yc;
    WORD                temp;
    register BYTE       stretchX, stretchY;

    // Move pointer to size information
    flashAddress = (FLASH_WORD *)bitmap + 1;
    // Read image size
    sizeY = *flashAddress;
    flashAddress++;
    sizeX = *flashAddress;
    flashAddress++;

    yc = top;
    for(y = 0; y < sizeY; y++)
    {
        tempFlashAddress = flashAddress;
        for(stretchY = 0; stretchY < stretch; stretchY++)
        {
            flashAddress = tempFlashAddress;
            xc = left;
            for(x = 0; x < sizeX; x++)
            {

                // Read pixels from flash
                temp = *flashAddress;
                flashAddress++;

                // Set color
                SetColor(temp);

                // Write pixel to screen
                for(stretchX = 0; stretchX < stretch; stretchX++)
                {
                    PutPixel(xc++, yc);
                }
            }

            yc++;
        }
    }
}
