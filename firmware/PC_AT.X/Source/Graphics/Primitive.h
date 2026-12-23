#define LEFT  	0
#define RIGHT  	1
#define CENTER  2

#define LEFT  	0
#define RIGHT  	1
#define CENTER  2
#define TOP     3
#define BOTTOM  4

#define GFX_COLOR   short

// *****************************************************************************/
#ifndef _PRIMITIVE_H
    #define _PRIMITIVE_H

/*********************************************************************
* Overview: Enumeration for gradient type
*********************************************************************/
typedef enum
{
    GRAD_NONE=0,                            // No Gradients to be drawn
    GRAD_DOWN,                              // gradient changes in the vertical direction
    GRAD_RIGHT,                             // gradient change in the horizontal direction
    GRAD_UP,                                // gradient changes in the vertical direction
    GRAD_LEFT,                              // gradient change in the horizontal direction
    GRAD_DOUBLE_VER,                        // two gradient transitions in the vertical direction
    GRAD_DOUBLE_HOR,                        // two gradient transitions in the horizontal direction
} GFX_GRADIENT_TYPE;


/*********************************************************************
* Overview: Primitive lines are drawn using line type and line thickness.
*			There are 3 line styles and 2 types of line thickness.
*
*********************************************************************/

// Solid Line Style
    #define SOLID_LINE  0

// Dotted Line Style
    #define DOTTED_LINE 1

// Dashed Line Style
    #define DASHED_LINE 4

// Normal Line (thickness is 1 pixel)
    #define NORMAL_LINE 0

// Thick Line (thickness is 3 pixels)
    #define THICK_LINE  1

/*********************************************************************
* Overview: Drawing bitmaps will have two modes, normal rendering
*			and stretched rendering. Stretched rendering effectively
*			doubles the image size in the horizontal and vertical
*			direction.
*
*********************************************************************/

// Normal image stretch code
    #define IMAGE_NORMAL    1

// Stretched image stretch code
    #define IMAGE_X2    2

// Current line style
extern SHORT    _lineType;

// Current line thickness
extern BYTE     _lineThickness;

// constants used for circle/arc computation
    #define SIN45   46341   // sin(45) * 2^16)
    #define ONEP25  81920   // 1.25 * 2^16

// Current cursor coordinates
extern SHORT    _cursorX;
extern SHORT    _cursorY;

// Font orientation
extern BYTE     _fontOrientation;

#define ORIENT_HOR  0
#define ORIENT_VER  1

// Character type used
#ifdef USE_MULTIBYTECHAR
        #define XCHAR   short
#else
     #define XCHAR   char
#endif

WORD            Arc(SHORT xL, SHORT yT, SHORT xR, SHORT yB, SHORT r1, SHORT r2, BYTE octant);
#define GetX()  _cursorX
#define GetY()  _cursorY
#define SetLineType(lnType) _lineType = lnType;
#define SetLineThickness(lnThickness)   _lineThickness = lnThickness;
WORD    Line(SHORT x1, SHORT y1, SHORT x2, SHORT y2);
#define LineRel(dX, dY) Line(GetX(), GetY(), GetX() + dX, GetY() + dY)
#define LineTo(x, y)    Line(_cursorX, _cursorY, x, y)
#ifndef USE_DRV_CIRCLE
      #define Circle(x, y, radius)    Bevel(x, y, x, y, radius)
#else
    WORD    Circle(SHORT x, SHORT y, SHORT radius);
#endif
WORD    Bevel(SHORT x1, SHORT y1, SHORT x2, SHORT y2, SHORT rad);
WORD    FillBevel(SHORT x1, SHORT y1, SHORT x2, SHORT y2, SHORT rad);
    #ifndef USE_DRV_FILLCIRCLE
        #define FillCircle(x1, y1, rad) FillBevel(x1, y1, x1, y1, rad)
    #endif // end of USE_DRV_FILLCIRCLE
#define Rectangle(left, top, right, bottom) Bevel(left, top, right, bottom, 0)
WORD    DrawPoly(SHORT numPoints, SHORT *polyPoints);

#endif // _PRIMITIVE_H
