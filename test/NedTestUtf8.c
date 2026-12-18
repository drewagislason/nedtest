/*!************************************************************************************************
  @file NedTestUtf8.c

  @brief  Test cases for ned UTF-8 support: NedUtf8CharLen/Get/Put, NedUtf8CharWidth,
          NedUtf8WidthAt, point movement by UTF-8 character, and NedPointSearch() with UTF-8.

  Copyright 2026 Drew Gislason

  Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
  associated documentation files (the "Software"), to deal in the Software without restriction,
  including without limitation the rights to use, copy, modify, merge, publish, distribute,
  sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
  furnished to do so, subject to the following conditions:

  The above copyright notice and this permission notice shall be included in all copies or
  substantial portions of the Software.

  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT
  NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
  NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
  DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

  @ingroup  ned_test

  All non-ASCII test strings use hex escapes, so this file is plain ASCII.

*///***********************************************************************************************
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include "Ned.h"
#include "NedTest2.h"
#include "NedBuffer.h"
#include "NedPoint.h"
#include "NedUtilStr.h"

// test strings
#define S_EACUTE    "\xc3\xa9"              // U+00E9 e acute, 2 bytes
#define S_EURO      "\xe2\x82\xac"          // U+20AC euro sign, 3 bytes
#define S_NI        "\xe4\xbd\xa0"          // U+4F60 CJK, wide, 3 bytes
#define S_HAO       "\xe5\xa5\xbd"          // U+597D CJK, wide, 3 bytes
#define S_APPLE     "\xf0\x9f\x8d\x8e"      // U+1F34E apple, emoji, 4 bytes
#define S_PIZZA     "\xf0\x9f\x8d\x95"      // U+1F355 pizza, emoji, 4 bytes
#define S_COMBINING "e\xcc\x81"             // e + U+0301 combining acute
#define S_WARN_VS   "\xe2\x9a\xa0\xef\xb8\x8f" // U+26A0 warning + U+FE0F variation selector

static unsigned m_checks;   // number of checks in current test case

/*-------------------------------------------------------------------------------------------------
  Count a check, and fail the test case if fOk is FALSE
-------------------------------------------------------------------------------------------------*/
static bool_t Check(bool_t fOk, const char *szWhat, long got, long expected)
{
  ++m_checks;
  if(!fOk)
  {
    NedLogPrintf("  FAIL: %s: got %ld (0x%lx), expected %ld (0x%lx)\n", szWhat, got, got,
      expected, expected);
    return FALSE;
  }
  return TRUE;
}

#define CheckEq(got, expected, szWhat)  NedTestAssert(Check((got) == (expected), szWhat, got, expected))

/*-------------------------------------------------------------------------------------------------
  Make a buffer chain holding sz (len bytes), with a small max buffer length so the text is split
  across several buffers in the chain.
-------------------------------------------------------------------------------------------------*/
static long SearchTimed(const char *szText, const char *szFind, nedPtSearchOpts_t opts,
  unsigned maxLen);

static sNedBuffer_t *MakeChain(const char *sz, long len, unsigned maxLen)
{
  sNedBuffer_t *pBufHead;

  NedBufSetMaxLen(maxLen);
  pBufHead = NedBufNew(1);
  if(pBufHead)
    NedBufInsert(pBufHead, 0, (const uint8_t *)sz, len);
  return pBufHead;
}

/*!------------------------------------------------------------------------------------------------
  NedUtf8CharLen(): valid 1, 2, 3 and 4 byte sequences, and boundary code points
-------------------------------------------------------------------------------------------------*/
void TcUtf8CharLenValid(void)
{
  static const struct { const char *sz; long len; unsigned exp; const char *szWhat; } aTests[] =
  {
    { "A",                      1, 1, "ASCII 'A'" },
    { "\x7f",                   1, 1, "ASCII 0x7f" },
    { "\x00",                   1, 1, "NUL" },
    { "\xc2\x80",               2, 2, "U+0080, first 2 byte" },
    { S_EACUTE,                 2, 2, "U+00E9 e acute" },
    { "\xdf\xbf",               2, 2, "U+07FF, last 2 byte" },
    { "\xe0\xa0\x80",           3, 3, "U+0800, first 3 byte" },
    { S_EURO,                   3, 3, "U+20AC euro" },
    { S_NI,                     3, 3, "U+4F60 CJK" },
    { "\xed\x9f\xbf",           3, 3, "U+D7FF, before surrogates" },
    { "\xee\x80\x80",           3, 3, "U+E000, after surrogates" },
    { "\xef\xbf\xbf",           3, 3, "U+FFFF, last 3 byte" },
    { "\xf0\x90\x80\x80",       4, 4, "U+10000, first 4 byte" },
    { S_APPLE,                  4, 4, "U+1F34E apple" },
    { "\xf4\x8f\xbf\xbf",       4, 4, "U+10FFFF, last code point" },
    { S_EACUTE "xyz",           5, 2, "2 byte followed by ASCII" },
  };
  unsigned  i;

  NedTestBegin();
  m_checks = 0;
  for(i = 0; i < NumElements(aTests); ++i)
    CheckEq(NedUtf8CharLen((const uint8_t *)aTests[i].sz, aTests[i].len), aTests[i].exp,
      aTests[i].szWhat);
  NedLogPrintf("  %u checks\n", m_checks);
  NedTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  NedUtf8CharLen(): invalid and incomplete sequences return 0
-------------------------------------------------------------------------------------------------*/
void TcUtf8CharLenInvalid(void)
{
  static const struct { const char *sz; long len; const char *szWhat; } aTests[] =
  {
    { "",                       0,  "len 0" },
    { "A",                     -1,  "negative len" },
    { "\x80",                   1,  "stray continuation 0x80" },
    { "\xbf",                   1,  "stray continuation 0xbf" },
    { "\xc0\x80",               2,  "overlong lead 0xc0" },
    { "\xc1\xbf",               2,  "overlong lead 0xc1" },
    { "\xf5\x80\x80\x80",       4,  "lead 0xf5, above U+10FFFF" },
    { "\xff",                   1,  "lead 0xff" },
    { "\xc3",                   1,  "incomplete 2 byte" },
    { "\xe2\x82",               2,  "incomplete 3 byte" },
    { "\xf0\x9f\x8d",           3,  "incomplete 4 byte" },
    { "\xc3\x28",               2,  "2 byte, bad continuation" },
    { "\xe2\x28\xac",           3,  "3 byte, bad 2nd byte" },
    { "\xe2\x82\x28",           3,  "3 byte, bad 3rd byte" },
    { "\xf0\x9f\x8d\x28",       4,  "4 byte, bad 4th byte" },
    { "\xe0\x9f\x80",           3,  "overlong 3 byte" },
    { "\xed\xa0\x80",           3,  "surrogate U+D800" },
    { "\xed\xbf\xbf",           3,  "surrogate U+DFFF" },
    { "\xf0\x8f\xbf\xbf",       4,  "overlong 4 byte" },
    { "\xf4\x90\x80\x80",       4,  "U+110000, above U+10FFFF" },
  };
  unsigned  i;

  NedTestBegin();
  m_checks = 0;
  for(i = 0; i < NumElements(aTests); ++i)
    CheckEq(NedUtf8CharLen((const uint8_t *)aTests[i].sz, aTests[i].len), 0, aTests[i].szWhat);
  NedLogPrintf("  %u checks\n", m_checks);
  NedTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  NedUtf8CharGet() decodes to the code point, NedUtf8CharPut() encodes it again
-------------------------------------------------------------------------------------------------*/
void TcUtf8GetPut(void)
{
  static const struct { const char *sz; unsigned len; nedKey_t cp; } aTests[] =
  {
    { "A",                  1, 0x0041 },
    { "\x7f",               1, 0x007f },
    { "\xc2\x80",           2, 0x0080 },
    { S_EACUTE,             2, 0x00e9 },
    { "\xdf\xbf",           2, 0x07ff },
    { "\xe0\xa0\x80",       3, 0x0800 },
    { S_EURO,               3, 0x20ac },
    { S_NI,                 3, 0x4f60 },
    { "\xef\xbf\xbf",       3, 0xffff },
    { "\xf0\x90\x80\x80",   4, 0x10000 },
    { S_APPLE,              4, 0x1f34e },
    { "\xf4\x8f\xbf\xbf",   4, 0x10ffff },
  };
  uint8_t   aOut[4];
  unsigned  i;
  unsigned  n;

  NedTestBegin();
  m_checks = 0;
  for(i = 0; i < NumElements(aTests); ++i)
  {
    CheckEq(NedUtf8CharGet((const uint8_t *)aTests[i].sz), (long)aTests[i].cp, "NedUtf8CharGet");

    memset(aOut, 0, sizeof(aOut));
    n = NedUtf8CharPut(aOut, aTests[i].cp);
    CheckEq(n, aTests[i].len, "NedUtf8CharPut length");
    Check(memcmp(aOut, aTests[i].sz, aTests[i].len) == 0, "NedUtf8CharPut bytes", aOut[0],
      (uint8_t)aTests[i].sz[0]);
  }

  // invalid code points can't be encoded
  CheckEq(NedUtf8CharPut(aOut, 0xd800), 0, "NedUtf8CharPut surrogate U+D800");
  CheckEq(NedUtf8CharPut(aOut, 0xdfff), 0, "NedUtf8CharPut surrogate U+DFFF");
  CheckEq(NedUtf8CharPut(aOut, 0x110000), 0, "NedUtf8CharPut U+110000");
  NedLogPrintf("  %u checks\n", m_checks);
  NedTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  NedUtf8CharWidth(): 0 for combining/zero width, 2 for wide/emoji, 1 otherwise
-------------------------------------------------------------------------------------------------*/
void TcUtf8CharWidth(void)
{
  static const struct { nedKey_t cp; unsigned exp; const char *szWhat; } aTests[] =
  {
    { 0x0041,  1, "'A'" },
    { 0x0009,  1, "tab (control)" },
    { 0x00e9,  1, "U+00E9 e acute" },
    { 0x03b1,  1, "U+03B1 alpha" },
    { 0x20ac,  1, "U+20AC euro" },
    { 0x0301,  0, "U+0301 combining acute" },
    { 0x20dd,  0, "U+20DD combining enclosing circle" },
    { 0xfe0f,  0, "U+FE0F variation selector-16" },
    { 0x200d,  0, "U+200D zero width joiner" },
    { 0x200b,  0, "U+200B zero width space" },
    { 0x4f60,  2, "U+4F60 CJK" },
    { 0x597d,  2, "U+597D CJK" },
    { 0xac00,  2, "U+AC00 Hangul" },
    { 0xff21,  2, "U+FF21 fullwidth A" },
    { 0x1f34e, 2, "U+1F34E apple emoji" },
    { 0x110000, 1, "invalid code point" },
  };
  unsigned  i;

  NedTestBegin();
  m_checks = 0;
  for(i = 0; i < NumElements(aTests); ++i)
    CheckEq(NedUtf8CharWidth(aTests[i].cp), aTests[i].exp, aTests[i].szWhat);
  NedLogPrintf("  %u checks\n", m_checks);
  NedTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  NedUtf8WidthAt(): width of the character at a byte position, including U+FE0F and invalid bytes
-------------------------------------------------------------------------------------------------*/
void TcUtf8WidthAt(void)
{
  static const struct { const char *sz; long len; unsigned exp; const char *szWhat; } aTests[] =
  {
    { "A",                  1, 1, "'A'" },
    { S_EACUTE,             2, 1, "e acute" },
    { S_NI,                 3, 2, "CJK" },
    { S_APPLE,              4, 2, "apple emoji" },
    { "\xcc\x81",           2, 0, "combining acute alone" },
    { S_WARN_VS,            6, 2, "warning sign + FE0F" },
    { "\xe2\x9a\xa0",       3, 1, "warning sign without FE0F" },
    { "\xe2\x9a\xa0" "x",   4, 1, "warning sign followed by 'x'" },
    { "1\xef\xb8\x8f",      4, 2, "'1' + FE0F" },
    { "\x80",               1, 1, "invalid byte" },
    { "\xff",               1, 1, "invalid lead 0xff" },
    { "\xe2\x82",           2, 1, "incomplete sequence" },
  };
  unsigned  i;

  NedTestBegin();
  m_checks = 0;
  for(i = 0; i < NumElements(aTests); ++i)
    CheckEq(NedUtf8WidthAt((const uint8_t *)aTests[i].sz, aTests[i].len), aTests[i].exp,
      aTests[i].szWhat);
  NedLogPrintf("  %u checks\n", m_checks);
  NedTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  Points move by whole UTF-8 characters, even when a character is split across buffers in the chain
-------------------------------------------------------------------------------------------------*/
void TcUtf8PointMove(void)
{
  // byte offsets of each character start, and the end of the text
  static const long aPos[] = { 0, 1, 3, 6, 7, 11, 12 };
  const char     *szText = "a" S_EACUTE S_NI "b" S_APPLE "c";
  long            len    = (long)strlen(szText);
  sNedBuffer_t   *pBufHead;
  sNedPoint_t     sPoint;
  unsigned        maxLen;
  unsigned        i;
  unsigned        n;
  long            pos;

  NedTestBegin();
  m_checks = 0;

  // max buffer length 4 and 5 force multi-byte characters to be split across buffers
  for(maxLen = 4; maxLen <= 64; maxLen += (maxLen < 6) ? 1 : 59)
  {
    pBufHead = MakeChain(szText, len, maxLen);
    if(!pBufHead)
    {
      NedTestFailed();
      break;
    }

    // forward
    NedPointInit(&sPoint, pBufHead);
    for(i = 0; i < NumElements(aPos); ++i)
    {
      pos = NedPointPos(&sPoint);
      CheckEq(pos, aPos[i], "forward char start");
      if(i + 1 < NumElements(aPos))
      {
        n = NedPointCharLen(&sPoint);
        CheckEq(n, aPos[i + 1] - aPos[i], "NedPointCharLen");
        NedPointCharNext(&sPoint);
      }
    }

    // backward
    for(i = NumElements(aPos) - 1; i > 0; --i)
    {
      NedPointCharPrev(&sPoint);
      pos = NedPointPos(&sPoint);
      CheckEq(pos, aPos[i - 1], "backward char start");
    }

    // advance by characters, and back
    NedPointInit(&sPoint, pBufHead);
    for(i = 0; i < 3; ++i)
      NedPointCharNext(&sPoint);
    CheckEq(NedPointPos(&sPoint), aPos[3], "forward 3 chars");
    for(i = 0; i < 2; ++i)
      NedPointCharPrev(&sPoint);
    CheckEq(NedPointPos(&sPoint), aPos[1], "back 2 chars");

    NedBufChainFree(pBufHead);
  }
  NedBufSetMaxLen(NEDBUF_SIZE);
  NedLogPrintf("  %u checks\n", m_checks);
  NedTestEnd();
}

/*!------------------------------------------------------------------------------------------------
  NedPointSearch() with UTF-8 search strings, forward and backward, case sensitive or not,
  whole word or not. Also checks that the signed-char fix works on macOS.
-------------------------------------------------------------------------------------------------*/
void TcUtf8Search(void)
{
  typedef struct
  {
    const char         *szText;
    const char         *szFind;
    nedPtSearchOpts_t   opts;
    long                expPos;     // expected position, -1 if not found
  } sSearch_t;

  static const sSearch_t aTests[] =
  {
    // forward
    { "abc " S_APPLE " def " S_PIZZA,        S_APPLE,  NEDPT_SEARCH_OPT_CASE_SENSITIVE, 4 },
    { "abc " S_APPLE " def " S_PIZZA,        S_PIZZA,  NEDPT_SEARCH_OPT_CASE_SENSITIVE, 13 },
    { "w " S_NI S_HAO " world " S_NI S_HAO,   S_NI S_HAO, NEDPT_SEARCH_OPT_CASE_SENSITIVE, 2 },
    { "x" S_EACUTE "y" S_EURO "z",           S_EURO,   NEDPT_SEARCH_OPT_CASE_SENSITIVE, 4 },
    { "hello world",                        "WORLD",  0, 6 },
    { "hello world",                        "WORLD",  NEDPT_SEARCH_OPT_CASE_SENSITIVE, -1 },
    { "caf" S_EACUTE " " S_APPLE,            "zz",     0, -1 },
    // backward
    { "abc " S_APPLE " def " S_PIZZA,        S_APPLE,  NEDPT_SEARCH_OPT_REVERSE, 4 },
    { "abc " S_APPLE " def " S_PIZZA,        S_PIZZA,  NEDPT_SEARCH_OPT_REVERSE, 13 },
    { S_NI S_HAO " x " S_NI S_HAO,           S_NI S_HAO, NEDPT_SEARCH_OPT_REVERSE, 9 },
    // whole word
    { "(" S_NI S_HAO ") " S_NI,              S_NI,     NEDPT_SEARCH_OPT_WHOLE_WORD, 9 },
    { "a" S_APPLE "b " S_APPLE "!",          S_APPLE,  NEDPT_SEARCH_OPT_WHOLE_WORD, 7 },
    { "a" S_APPLE "b",                       S_APPLE,  NEDPT_SEARCH_OPT_WHOLE_WORD, -1 },
    // mixed ASCII and UTF-8 in the search string
    { "ab c" S_EACUTE "d c" S_EACUTE "d",    "c" S_EACUTE "d", NEDPT_SEARCH_OPT_CASE_SENSITIVE, 3 },
    // backward, case insensitive, with UTF-8 characters next to the match
    { S_NI " Hello " S_HAO " hELLo " S_APPLE,  "hello",  NEDPT_SEARCH_OPT_REVERSE, 14 },
    { S_NI " Hello " S_HAO " hELLo " S_APPLE,  "HELLO",  NEDPT_SEARCH_OPT_REVERSE | NEDPT_SEARCH_OPT_CASE_SENSITIVE, -1 },
    // case insensitive, UTF-8 bytes >= 0x80 must compare equal to themselves (signed char)
    { "x " S_EURO " y " S_NI S_HAO,          S_NI S_HAO, 0, 8 },
    { "x " S_EURO " y " S_NI S_HAO,          S_EURO,     0, 2 },
  };
  sNedBuffer_t   *pBufHead;
  sNedPoint_t     sPoint;
  unsigned        i;
  unsigned        maxLen;
  bool_t          fFound;
  long            pos;

  NedTestBegin();
  m_checks = 0;
  // small max buffer lengths split multi-byte characters across buffers in the chain.
  // Reverse searches run in a child process with a time limit, because reverse search can
  // loop forever when a multi-byte character is split across buffers (ned bug).
  for(maxLen = 4; maxLen <= 64; maxLen += (maxLen < 12) ? 1 : 52)
  {
    for(i = 0; i < NumElements(aTests); ++i)
    {
      pBufHead = MakeChain(aTests[i].szText, (long)strlen(aTests[i].szText), maxLen);
      if(!pBufHead)
      {
        NedTestFailed();
        break;
      }
      NedPointInit(&sPoint, pBufHead);
      if(aTests[i].opts & NEDPT_SEARCH_OPT_REVERSE)
        NedPointFileBottom(&sPoint);

      if(aTests[i].opts & NEDPT_SEARCH_OPT_REVERSE)
      {
        NedBufChainFree(pBufHead);
        pos = SearchTimed(aTests[i].szText, aTests[i].szFind, aTests[i].opts, maxLen);
      }
      else
      {
        fFound = NedPointSearch(&sPoint, aTests[i].szFind, aTests[i].opts);
        pos = fFound ? NedPointPos(&sPoint) : -1;
        NedBufChainFree(pBufHead);
      }
      if(pos != aTests[i].expPos)
        NedLogPrintf("  search %u, maxLen %u, opts 0x%x\n", i, maxLen, aTests[i].opts);
      CheckEq(pos, aTests[i].expPos, "NedPointSearch position");
    }
  }
  NedBufSetMaxLen(NEDBUF_SIZE);
  NedLogPrintf("  %u checks\n", m_checks);
  NedTestEnd();
}

/*-------------------------------------------------------------------------------------------------
  Copy the whole buffer chain into szOut. Returns the length.
-------------------------------------------------------------------------------------------------*/
static long ChainGet(sNedBuffer_t *pBufHead, char *szOut, long maxLen)
{
  sNedPoint_t   sPoint;
  long          len;

  NedPointInit(&sPoint, pBufHead);
  len = NedPointFileSize(&sPoint);
  if(len > maxLen - 1)
    len = maxLen - 1;
  len = NedPointMemGet((uint8_t *)szOut, &sPoint, len);
  szOut[len] = '\0';
  return len;
}

/*!------------------------------------------------------------------------------------------------
  Clipboard: copy a UTF-8 selection, cut a UTF-8 selection, and paste it back. Multi-byte
  characters must stay whole, also when they are split across buffers in the chain.
-------------------------------------------------------------------------------------------------*/
void TcUtf8Clipboard(void)
{
  const char     *szText = "a" S_EACUTE S_NI "b" S_APPLE "c";
  // offsets: a 0, e-acute 1, CJK 3, b 6, apple 7, c 11, end 12
  sNedBuffer_t   *pBufHead;
  sNedBuffer_t   *pClipHead;
  sNedPoint_t     sPoint;
  sNedPoint_t     sThat;
  sNedPoint_t     sClip;
  char            szOut[64];
  unsigned        maxLen;
  long            n;

  NedTestBegin();
  m_checks = 0;

  for(maxLen = 4; maxLen <= 64; maxLen += (maxLen < 6) ? 1 : 59)
  {
    pClipHead = NedBufNew(2);
    if(!pClipHead)
    {
      NedTestFailed();
      break;
    }
    NedPointInit(&sClip, pClipHead);

    // copy e-acute, CJK and 'b' (offsets 1 to 7)
    pBufHead = MakeChain(szText, (long)strlen(szText), maxLen);
    NedPointInit(&sPoint, pBufHead);
    NedPointFileGotoPos(&sPoint, 1);
    sThat = sPoint;
    NedPointFileGotoPos(&sThat, 7);
    n = NedPointClipCopy(&sClip, &sPoint, &sThat);
    CheckEq(n, 6, "NedPointClipCopy length");
    ChainGet(pClipHead, szOut, sizeof(szOut));
    Check(strcmp(szOut, S_EACUTE S_NI "b") == 0, "NedPointClipCopy bytes", szOut[0], 0xc3);
    ChainGet(pBufHead, szOut, sizeof(szOut));
    Check(strcmp(szOut, szText) == 0, "copy doesn't change the text", szOut[0], 'a');

    // paste the clipboard before the apple (offset 7)
    NedPointFileGotoPos(&sPoint, 7);
    n = NedPointClipPaste(&sPoint, &sClip);
    CheckEq(n, 6, "NedPointClipPaste length");
    ChainGet(pBufHead, szOut, sizeof(szOut));
    Check(strcmp(szOut, "a" S_EACUTE S_NI "b" S_EACUTE S_NI "b" S_APPLE "c") == 0,
      "NedPointClipPaste bytes", szOut[0], 'a');
    CheckEq(NedPointPos(&sPoint), 13, "paste leaves point after pasted text");

    // cut the apple (offsets 7 to 11) into the clipboard
    NedBufChainFree(pBufHead);
    pBufHead = MakeChain(szText, (long)strlen(szText), maxLen);
    NedPointClipClear(&sClip);
    NedPointInit(&sPoint, pBufHead);
    NedPointFileGotoPos(&sPoint, 7);
    sThat = sPoint;
    NedPointFileGotoPos(&sThat, 11);
    n = NedPointClipCut(&sClip, &sPoint, &sThat);
    CheckEq(n, 4, "NedPointClipCut length");
    ChainGet(pClipHead, szOut, sizeof(szOut));
    Check(strcmp(szOut, S_APPLE) == 0, "NedPointClipCut clipboard bytes", szOut[0], 0xf0);
    ChainGet(pBufHead, szOut, sizeof(szOut));
    Check(strcmp(szOut, "a" S_EACUTE S_NI "bc") == 0, "NedPointClipCut text bytes", szOut[0], 'a');

    // paste it back where it was cut
    n = NedPointClipPaste(&sPoint, &sClip);
    CheckEq(n, 4, "paste cut text length");
    ChainGet(pBufHead, szOut, sizeof(szOut));
    Check(strcmp(szOut, szText) == 0, "cut and paste restores text", szOut[0], 'a');

    NedBufChainFree(pBufHead);
    NedBufChainFree(pClipHead);
  }
  NedBufSetMaxLen(NEDBUF_SIZE);
  NedLogPrintf("  %u checks\n", m_checks);
  NedTestEnd();
}

/*-------------------------------------------------------------------------------------------------
  Run one NedPointSearch() in a child process with a 2 second limit, so a search that loops
  forever fails the test instead of hanging the suite.

  @return   position found, -1 if not found, -2 if the search didn't finish in time
-------------------------------------------------------------------------------------------------*/
static long SearchTimed(const char *szText, const char *szFind, nedPtSearchOpts_t opts,
  unsigned maxLen)
{
  pid_t   pid;
  int     status = 0;
  long    pos = -2;

  pid = fork();
  if(pid == 0)
  {
    sNedBuffer_t   *pBufHead = MakeChain(szText, (long)strlen(szText), maxLen);
    sNedPoint_t     sPoint;
    bool_t          fFound;

    alarm(2);
    NedPointInit(&sPoint, pBufHead);
    if(opts & NEDPT_SEARCH_OPT_REVERSE)
      NedPointFileBottom(&sPoint);
    fFound = NedPointSearch(&sPoint, szFind, opts);
    _exit(fFound ? (int)NedPointPos(&sPoint) : 200);
  }
  if(pid < 0)
    return -2;

  waitpid(pid, &status, 0);
  if(WIFEXITED(status))
  {
    pos = WEXITSTATUS(status);
    if(pos == 200)
      pos = -1;
  }
  else if(WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM)
    NedLogPrintf("  reverse search didn't finish: max buffer length %u\n", maxLen);
  NedBufSetMaxLen(NEDBUF_SIZE);
  return pos;
}

/*!------------------------------------------------------------------------------------------------
  Reverse NedPointSearch() with multi-byte characters split across buffers.

  Known ned bug: NedPointCharPrev() doesn't step back to the first byte of a 3 or 4 byte character
  when it lands on a continuation byte that isn't the last byte of that character. Reverse search
  can land there when a failed match ends at a buffer boundary inside the character, and then the
  search keeps jumping between the same two positions forever. Each search runs in a child process
  with a 2 second limit, so this test fails instead of hanging.
-------------------------------------------------------------------------------------------------*/
void TcUtf8SearchReverseSplit(void)
{
  static const struct { const char *szText; const char *szFind; long expPos; } aTests[] =
  {
    { "abc " S_APPLE " def " S_PIZZA,       S_APPLE,    4 },
    { "abc " S_APPLE " def " S_PIZZA,       S_PIZZA,    13 },
    { "w " S_NI S_HAO " world " S_NI S_HAO, S_NI S_HAO, 15 },
    { S_NI S_HAO " x " S_NI S_HAO,          S_NI S_HAO, 9 },
  };
  unsigned  i;
  unsigned  maxLen;
  long      pos;

  NedTestBegin();
  m_checks = 0;
  for(maxLen = 3; maxLen <= 16; ++maxLen)
  {
    for(i = 0; i < NumElements(aTests); ++i)
    {
      pos = SearchTimed(aTests[i].szText, aTests[i].szFind, NEDPT_SEARCH_OPT_REVERSE, maxLen);
      if(pos != aTests[i].expPos)
        NedLogPrintf("  reverse split search %u, maxLen %u\n", i, maxLen);
      CheckEq(pos, aTests[i].expPos, "reverse NedPointSearch across split buffers");
    }
  }
  NedLogPrintf("  %u checks\n", m_checks);
  NedTestEnd();
}

int main(int argc, char *argv[])
{
  const sTestCase_t   aTestCases[] =
  {
    { "TcUtf8CharLenValid",   TcUtf8CharLenValid },
    { "TcUtf8CharLenInvalid", TcUtf8CharLenInvalid },
    { "TcUtf8GetPut",         TcUtf8GetPut },
    { "TcUtf8CharWidth",      TcUtf8CharWidth },
    { "TcUtf8WidthAt",        TcUtf8WidthAt },
    { "TcUtf8PointMove",      TcUtf8PointMove },
    { "TcUtf8Search",         TcUtf8Search },
    { "TcUtf8Clipboard",      TcUtf8Clipboard },
    { "TcUtf8SearchReverseSplit", TcUtf8SearchReverseSplit }
  };
  hTestSuite_t        hSuite;
  int                 ret;

  NedTestInit(argc, argv);
  hSuite = NedTestNew("NedTestUtf8", NumElements(aTestCases), aTestCases);
  NedTestRun(hSuite);
  ret = NedTestSummary(hSuite);
  NedTestFree(hSuite);

  return ret;
}
