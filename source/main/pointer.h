/****************************************************************************
 * WiiMC+
 *
 * pointer.h
 * The Wii Remote pointer made easier to aim (three settings, General):
 * - Steady Pointer: the shaking of the hand filtered out, without slowing
 *   down a real movement (pointerSteady)
 * - Stable Click: A counts where the pointer was just before the press,
 *   not where pressing the button moved the remote (pointerStableClick)
 * - Sticky Rows: the selected row of a list keeps the pointer until it is
 *   well into the next row (pointerStickyRows, used by the list widgets)
 ***************************************************************************/

#ifndef _POINTER_H_
#define _POINTER_H_

#include <wiiuse/wpad.h>

// UpdatePads (input.cpp), after the remote was read: filters the pointer and
// holds it where it was at the press of A (both only if switched on)
void PointerFilter(WPADData *wp);

// the selected row keeps the pointer while it is less than this many pixels
// past its edge (0: Sticky Rows off)
int PointerStickyMargin();

// fix321: moving through a list with the arrow buttons, the pointer resting
// on it no longer takes the selection back; it counts again only once the
// remote really moved (KEYNAV_RELEASE pixels). PointerKeyNav: an arrow was
// pressed. PointerHoverPaused: true while the pointer must not select rows
void PointerKeyNav(const WPADData *wp);
bool PointerHoverPaused(const WPADData *wp);

// fix322: the height of a row of the lists (Row Size: 32, 40, 48, 64 pixels)
// and the size of its text,
// and how many rows fit where the caller planned rows32 rows of 32 pixels.
// fileBrowserRows: the rows of the file list shown now (fileop.cpp)
int ListRowHeight();
int ListTextSize();
int ListRowsFor(int rows32);
extern int fileBrowserRows;

// the list being used (its Update): screen y of the top of its first row, row
// height, rows. ListRowY: the middle of row n (0 = first shown), -1 if none.
// Used by the test scenarios ("punta-riga <n>"), whatever the Row Size
void ListSeen(int top, int rowH, int rows);
void ListSeenRows(const int *mid, int rows); // the middle of each row (rows not evenly spaced)
int ListRowY(int n);

class GuiTrigger;
class GuiElement;
// lists (gui_filebrowser.cpp, gui_optionbrowser.cpp): when Sticky Rows is on
// and the pointer is just past the top or bottom edge of the selected row
// (and across its width), *out becomes a copy of t with the pointer moved
// inside that row, and true is returned: the rows are then updated with
// *out, so the next row is neither selected nor pressed. False: use t.
bool PointerStickToRow(GuiTrigger *t, GuiElement *row, GuiTrigger *out);

#endif
