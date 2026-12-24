// Перевод текста между раскладками ЙЦУКЕН и QWERTY по физическим клавишам.
#pragma once
static const WCHAR EN[] = u"`qwertyuiop[]asdfghjkl;'zxcvbnm,./~QWERTYUIOP{}ASDFGHJKL:\"ZXCVBNM<>?@#$^&|";
static const WCHAR RU[] = u"ёйцукенгшщзхъфывапролджэячсмитьбю.ЁЙЦУКЕНГШЩЗХЪФЫВАПРОЛДЖЭЯЧСМИТЬБЮ,\"№;:?/";
enum { NONE, LAT, CYR };

static int script(WCHAR c) {
  if ((c | 32) >= 'a' && (c | 32) <= 'z') return LAT;
  if ((c >= 0x410 && c <= 0x44F) || c == 0x401 || c == 0x451) return CYR;
  return NONE;
}
static int isSpace(WCHAR c) { return c == ' ' || (c >= 9 && c <= 13) || c == 0xA0; }
static WCHAR mapChar(WCHAR c, int from) {
  const WCHAR *a = from == LAT ? EN : RU, *b = from == LAT ? RU : EN;
  for (int i = 0; a[i]; i++) if (a[i] == c) return b[i];
  return c;
}
// Направление задаёт последняя буква: её набрали только что, значит она и «не та».
// Уже правильные куски на другом языке остаются как есть, а знак препинания
// относится к буквам своего слова. Возвращает исходный алфавит или NONE, если букв нет.
static int convert(const WCHAR *s, int n, WCHAR *out) {
  int from = NONE;
  for (int i = n; i-- > 0 && !from;) from = script(s[i]);
  int cur = from;
  for (int i = 0; i < n;) {
    int e = i;
    while (e < n && isSpace(s[e])) { out[e] = s[e]; e++; }
    i = e;
    while (e < n && !isSpace(s[e])) e++;
    for (int k = i; k < e; k++) if (script(s[k])) { cur = script(s[k]); break; }
    for (; i < e; i++) {
      if (script(s[i])) cur = script(s[i]);
      out[i] = cur == from && from ? mapChar(s[i], from) : s[i];
    }
  }
  return from;
}
