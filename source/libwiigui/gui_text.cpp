/****************************************************************************
 * libwiigui
 *
 * Tantric 2009-2012
 *
 * gui_text.cpp
 *
 * GUI class definitions
 ***************************************************************************/

#include "gui.h"
#include "utils/gettext.h"

// The menu draws texts in the GUI thread while the main thread (and others)
// change them: SetText freed the characters Draw was copying or writing
// (scrolling texts write into their line buffer every frame), so freed memory
// was written over and malloc/free crashed later at random. Every change and
// every draw of a text now holds this lock (recursive: Draw may call
// GetTextWidth).
#include <ogc/mutex.h>
#include <ogc/machine/processor.h>
static mutex_t textLock = LWP_MUTEX_NULL;
struct TextLocker {
	TextLocker()
	{
		if(textLock == LWP_MUTEX_NULL) // first use (threads are running by then)
		{
			u32 level;
			_CPU_ISR_Disable(level);
			if(textLock == LWP_MUTEX_NULL)
				LWP_MutexInit(&textLock, true);
			_CPU_ISR_Restore(level);
		}
		LWP_MutexLock(textLock);
	}
	~TextLocker() { LWP_MutexUnlock(textLock); }
};

static GXColor presetColor = (GXColor){255, 255, 255, 255};
static int currentSize = 0;
static int presetSize = 0;
static int presetMaxWidth = 0;
static int presetAlignmentHor = 0;
static int presetAlignmentVert = 0;
static u16 presetStyle = 0;

#define TEXT_SCROLL_DELAY			8
#define	TEXT_SCROLL_INITIAL_DELAY	6


/**
 * Constructor for the GuiText class.
 */
GuiText::GuiText(const char * t, int s, const GXColor &c)
{
	origText = NULL;
	text = NULL;
	size = s;
	color = c;
	colorRole = LookRole(c);
	alpha = c.a;
	style = FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE;
	maxWidth = 0;
	wrap = false;
	textDynNum = 0;
	ellipsis = false;
	textScroll = SCROLL_NONE;
	textScrollPos = 0;
	textScrollInitialDelay = TEXT_SCROLL_INITIAL_DELAY;
	textScrollDelay = TEXT_SCROLL_DELAY;
	textScrollLast = FrameTimer;

	alignmentHor = ALIGN_CENTRE;
	alignmentVert = ALIGN_MIDDLE;

	if(t)
	{
		origText = gui_strdup(t);
		text = this->ToWchar(gettext(t));
	}

	for(int i=0; i < 20; i++)
		textDyn[i] = NULL;
}

/**
 * Constructor for the GuiText class, uses presets
 */
GuiText::GuiText(const char * t)
{
	origText = NULL;
	text = NULL;
	size = presetSize;
	color = presetColor;
	colorRole = -1;
	alpha = presetColor.a;
	style = presetStyle;
	maxWidth = presetMaxWidth;
	wrap = false;
	textDynNum = 0;
	ellipsis = false;
	textScroll = SCROLL_NONE;
	textScrollPos = 0;
	textScrollInitialDelay = TEXT_SCROLL_INITIAL_DELAY;
	textScrollDelay = TEXT_SCROLL_DELAY;
	textScrollLast = FrameTimer;

	alignmentHor = presetAlignmentHor;
	alignmentVert = presetAlignmentVert;

	if(t)
	{
		origText = gui_strdup(t);
		text = this->ToWchar(gettext(t));
	}

	for(int i=0; i < 20; i++)
		textDyn[i] = NULL;
}

/**
 * Destructor for the GuiText class.
 */
GuiText::~GuiText()
{
	TextLocker lock;
	if(origText)
		gui_free(origText);
	if(text)
		delete[] text;

	for(int i=0; i < textDynNum; i++)
		if(textDyn[i])
			delete[] textDyn[i];
}

// overloaded new operator
void *GuiText::operator new(size_t size)
{
	void *p = gui_malloc(size);

	if (!p)
	{
		bad_alloc ba;
		throw ba;
	}
	return p;
}

// overloaded delete operator
void GuiText::operator delete(void *p)
{
	gui_free(p);
}

// overloaded new operator for arrays
void *GuiText::operator new[](size_t size)
{
	void *p = gui_malloc(size);

	if (!p)
	{
		bad_alloc ba;
		throw ba;
	}
	return p;
}

// overloaded delete operator for arrays
void GuiText::operator delete[](void *p)
{
	gui_free(p);
}

// true if a wrapped line may end just before text[i]
static bool IsCJK(wchar_t c)
{
	return (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) ||
		(c >= 0xFF00 && c <= 0xFFEF) || (c >= 0xAC00 && c <= 0xD7AF); // + hangul
}

static bool IsBreakBefore(const wchar_t *text, u32 i)
{
	wchar_t c = text[i], prev = text[i-1];
	// never start a line with closing punctuation or a small kana mark
	if(wcschr(L"\u3001\u3002\uFF0C\uFF0E\u300D\u300F\uFF09\uFF01\uFF1F\u30FC\u2026\uFF1A\u30FB\u3063\u30C3\u3083\u3085\u3087\u30E3\u30E5\u30E7)]!?,.:;", c))
		return false;
	// nor end one with opening punctuation
	if(wcschr(L"\u300C\u300E\uFF08(", prev))
		return false;
	return c == ' ' || IsCJK(c) || IsCJK(prev);
}

extern "C" void NoteTextForFont(const wchar_t *t); // menu.cpp



wchar_t* GuiText::ToWchar(const char* t)
{
	wchar_t *str = new wchar_t[strlen(t) + 1];

	if(!str)
		return NULL;

	int bt = mbstowcs(str, t, strlen(t));
	if (bt > 0)
	{
		str[bt] = (wchar_t)'\0';
		EmojiCleanText(str); // fix555: the common emoji drawn, the others away
		NoteTextForFont(str); // Japanese/Chinese/Korean: the menu loads a font for them
		return str;
	}

	wchar_t *temp = str;
	while((*temp++ = *t++));
	return str;
}

void GuiText::SetText(const char * t)
{
	TextLocker lock;
	if(t && origText && strcmp(t, origText) == 0)
		return;
	
	if(origText)
		gui_free(origText);
	if(text)
		delete[] text;

	for(int i=0; i < textDynNum; i++)
		if(textDyn[i])
			delete[] textDyn[i];

	origText = NULL;
	text = NULL;
	textDynNum = 0;
	textScrollPos = 0;
	textScrollInitialDelay = TEXT_SCROLL_INITIAL_DELAY;

	if(t)
	{
		origText = gui_strdup(t);
		text = this->ToWchar(gettext(t));
	}
}

void GuiText::SetWText(wchar_t * t)
{
	TextLocker lock;
	if(origText)
		gui_free(origText);
	if(text)
		delete[] text;

	for(int i=0; i < textDynNum; i++)
		if(textDyn[i])
			delete[] textDyn[i];

	origText = NULL;
	text = NULL;
	textDynNum = 0;
	textScrollPos = 0;
	textScrollInitialDelay = TEXT_SCROLL_INITIAL_DELAY;

	if(t)
	{
		text = new wchar_t[wcslen(t) + 1];
		wcscpy(text, t);
		NoteTextForFont(text);
	}
}

int GuiText::GetLength()
{
	TextLocker lock;
	if(!text)
		return 0;

	return wcslen(text);
}

void GuiText::SetPresets(int sz, GXColor c, int w, u16 s, int h, int v)
{
	presetSize = sz;
	presetColor = c;
	presetStyle = s;
	presetMaxWidth = w;
	presetAlignmentHor = h;
	presetAlignmentVert = v;
}

void GuiText::SetFontSize(int s)
{
	size = s;
}

void GuiText::SetEllipsis(bool e)
{
	if(ellipsis == e)
		return;
	ellipsis = e;
	SetMaxWidth(maxWidth); // the cut text is made again
}

void GuiText::SetMaxWidth(int width)
{
	TextLocker lock;
	maxWidth = width;

	for(int i=0; i < textDynNum; i++)
	{
		if(textDyn[i])
		{
			delete[] textDyn[i];
			textDyn[i] = NULL;
		}
	}

	textDynNum = 0;
}

// the lines of a wrapped text (textDyn): a line may end before a space,
// or before/after a CJK character (Japanese has no spaces between words);
// a word too long for the line is cut where it doesn't fit; a new line
// ('\n') ends one. With the font of currentSize
void GuiText::WrapLines()
{
	u32 textlen = wcslen(text);
	u32 start = 0;
	int linenum = 0;

	while(start < textlen && linenum < 20)
	{
		while(start < textlen && text[start] == ' ')
			++start;
		if(start >= textlen)
			break;

		textDyn[linenum] = new wchar_t[textlen + 1];
		if(!textDyn[linenum])
			return;
		textDyn[linenum][0] = 0;

		u32 end = start, lastBreak = 0, ch;
		bool newline = false;
		for(ch = start; ch < textlen; ++ch)
		{
			if(text[ch] == '\n')
			{
				newline = true;
				break;
			}
			if(ch > start && IsBreakBefore(text, ch))
				lastBreak = ch;

			textDyn[linenum][ch-start] = text[ch];
			textDyn[linenum][ch-start+1] = 0;

			if(ch > start && fontSystem[currentSize]->getWidth(textDyn[linenum]) > maxWidth)
				break;
		}

		if(newline)
			end = ch; // the line ends here, the next after the '\n'
		else if(ch >= textlen)
			end = textlen; // the rest fits
		else if(lastBreak > start)
			end = lastBreak;
		else
			end = ch; // no break point: cut the word

		textDyn[linenum][end-start] = 0;
		// drop trailing spaces
		int last = (int)(end-start) - 1;
		while(last >= 0 && textDyn[linenum][last] == ' ')
			textDyn[linenum][last--] = 0;

		++linenum;
		start = newline ? end + 1 : end;
	}
	textDynNum = linenum;
}

// how many lines a wrapped text takes (1 when not wrapped): to make room
// for it (the messages)
int GuiText::GetLineCount()
{
	TextLocker lock;
	if(!text)
		return 0;
	if(!wrap || maxWidth == 0)
		return 1;
	int newSize = size * this->GetScale();
	if(newSize > MAX_FONT_SIZE)
		newSize = MAX_FONT_SIZE;
	if(newSize != currentSize)
	{
		ChangeFontSize(newSize);
		if(!fontSystem[newSize])
			fontSystem[newSize] = new FreeTypeGX(newSize);
		currentSize = newSize;
	}
	if(textDynNum == 0)
		WrapLines();
	return textDynNum;
}

int GuiText::GetTextWidth()
{
	TextLocker lock;
	if(!text)
		return 0;

	if(currentSize != size)
	{
		ChangeFontSize(size);

		if(!fontSystem[size])
			fontSystem[size] = new FreeTypeGX(size);

		currentSize = size;
	}
	return fontSystem[size]->getWidth(text);
}

void GuiText::SetWrap(bool w, int width)
{
	TextLocker lock;
	wrap = w;
	maxWidth = width;

	for(int i=0; i < textDynNum; i++)
	{
		if(textDyn[i])
		{
			delete[] textDyn[i];
			textDyn[i] = NULL;
		}
	}

	textDynNum = 0;
}

void GuiText::SetScroll(int s)
{
	TextLocker lock;
	if(textScroll == s)
		return;

	for(int i=0; i < textDynNum; i++)
	{
		if(textDyn[i])
		{
			delete[] textDyn[i];
			textDyn[i] = NULL;
		}
	}

	textDynNum = 0;

	textScroll = s;
	textScrollPos = 0;
	textScrollInitialDelay = TEXT_SCROLL_INITIAL_DELAY;
	textScrollDelay = TEXT_SCROLL_DELAY;
	textScrollLast = FrameTimer;
}

void GuiText::SetColor(const GXColor &c)
{
	color = c;
	colorRole = LookRole(c);
	alpha = c.a;
}

void GuiText::SetStyle(u16 s)
{
	style = s;
}

void GuiText::SetAlignment(int hor, int vert)
{
	style = 0;

	switch(hor)
	{
		case ALIGN_LEFT:
			style |= FTGX_JUSTIFY_LEFT;
			break;
		case ALIGN_RIGHT:
			style |= FTGX_JUSTIFY_RIGHT;
			break;
		default:
			style |= FTGX_JUSTIFY_CENTER;
			break;
	}
	switch(vert)
	{
		case ALIGN_TOP:
			style |= FTGX_ALIGN_TOP;
			break;
		case ALIGN_BOTTOM:
			style |= FTGX_ALIGN_BOTTOM;
			break;
		default:
			style |= FTGX_ALIGN_MIDDLE;
			break;
	}

	alignmentHor = hor;
	alignmentVert = vert;
}

void GuiText::ResetText()
{
	TextLocker lock;
	if(!origText)
		return;
	if(text)
		delete[] text;

	text = this->ToWchar(gettext(origText));

	for(int i=0; i < textDynNum; i++)
	{
		if(textDyn[i])
		{
			delete[] textDyn[i];
			textDyn[i] = NULL;
		}
	}

	textDynNum = 0;
	currentSize = 0;
}

/**
 * Draw the text on screen
 */
void GuiText::Draw()
{
	TextLocker lock;
	if(!text)
		return;

	if(!this->IsVisible())
		return;

	GXColor c = LookColor(colorRole, color); // the theme now (look_roles.h)
	c.a = this->GetAlpha();

	int newSize = size*this->GetScale();

	if(newSize > MAX_FONT_SIZE)
		newSize = MAX_FONT_SIZE;

	if(newSize != currentSize)
	{
		ChangeFontSize(newSize);
		if(!fontSystem[newSize])
			fontSystem[newSize] = new FreeTypeGX(newSize);
		currentSize = newSize;
	}

	if(maxWidth == 0)
	{
		fontSystem[currentSize]->drawText(this->GetLeft(), this->GetTop(), text, c, style);
		this->UpdateEffects();
		return;
	}

	u32 textlen = wcslen(text);

	if(textlen == 0)
		return;

	if(wrap)
	{
		if(textDynNum == 0)
			WrapLines();

		int lineheight = newSize + 6;
		int voffset = 0;

		if(alignmentVert == ALIGN_MIDDLE)
			voffset = (lineheight >> 1) * (1-textDynNum);

		int left = this->GetLeft();
		int top  = this->GetTop() + voffset;

		for(int i=0; i < textDynNum; ++i)
			fontSystem[currentSize]->drawText(left, top+i*lineheight, textDyn[i], c, style);
	}
	else
	{
		if(textDynNum == 0)
		{
			textDyn[0] = new wchar_t[textlen + 2]; // + 1: room for the "…"
			wcscpy(textDyn[0], text);

			if(!textDyn[0])
				return;

			textDynNum = 1;

			int len = textlen;

			if(ellipsis && textScroll != SCROLL_HORIZONTAL &&
				fontSystem[currentSize]->getWidth(textDyn[0]) > maxWidth)
			{
				// as short as needed for the text and the "…" to fit (the
				// spaces before the "…" go: "Italiano…", not "Italiano …")
				do
				{
					textDyn[0][--len] = 0;
					while(len > 0 && textDyn[0][len-1] == L' ')
						textDyn[0][--len] = 0;
					textDyn[0][len] = 0x2026;
					textDyn[0][len+1] = 0;
				} while(len > 0 && fontSystem[currentSize]->getWidth(textDyn[0]) > maxWidth);
			}
			else
			{
				while(len > 0 && fontSystem[currentSize]->getWidth(textDyn[0]) > maxWidth)
					textDyn[0][--len] = 0;
			}
		}

		if(textScroll == SCROLL_HORIZONTAL)
		{
			if(fontSystem[currentSize]->getWidth(text) > maxWidth && (FrameTimer - textScrollLast >= (u32)textScrollDelay))
			{
				// fix546: a step when enough screen refreshes have passed since
				// the last one, not when FrameTimer is a multiple of the delay:
				// during a video FrameTimer moves with the refreshes (video.cpp,
				// DrawMPlayerGui), not one by one, and before it did not move at
				// all (the title stood still, or moved at every frame)
				textScrollLast = FrameTimer;
				if(textScrollInitialDelay)
				{
					--textScrollInitialDelay;
				}
				else
				{
					++textScrollPos;
					if((u32)textScrollPos > textlen-1)
					{
						textScrollPos = 0;
						textScrollInitialDelay = TEXT_SCROLL_INITIAL_DELAY;
					}

					wcscpy(textDyn[0], &text[textScrollPos]);
					u32 dynlen = wcslen(textDyn[0]);

					if(dynlen+2 < textlen)
					{
						textDyn[0][dynlen] = ' ';
						textDyn[0][dynlen+1] = ' ';
						textDyn[0][dynlen+2] = 0;
						dynlen += 2;
					}

					if(fontSystem[currentSize]->getWidth(textDyn[0]) > maxWidth)
					{
						while(dynlen > 0 && fontSystem[currentSize]->getWidth(textDyn[0]) > maxWidth)
							textDyn[0][--dynlen] = 0;
					}
					else
					{
						int i = 0;

						while(fontSystem[currentSize]->getWidth(textDyn[0]) < maxWidth && dynlen+1 < textlen)
						{
							textDyn[0][dynlen] = text[i++];
							textDyn[0][++dynlen] = 0;
						}

						// (dynlen can be 0 or 1: never write before the buffer)
						if(fontSystem[currentSize]->getWidth(textDyn[0]) > maxWidth)
						{
							if(dynlen >= 2) textDyn[0][dynlen-2] = 0;
						}
						else if(dynlen >= 1)
							textDyn[0][dynlen-1] = 0;
					}
				}
			}
		}
		fontSystem[currentSize]->drawText(this->GetLeft(), this->GetTop(), textDyn[0], c, style);
	}
	this->UpdateEffects();
}
