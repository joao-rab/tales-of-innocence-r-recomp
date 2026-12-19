#ifndef INNOCENCE_MENU_LANGUAGES_H
#define INNOCENCE_MENU_LANGUAGES_H

#include <algorithm>
#include <string_view>

namespace menu_languages {
enum { Portuguese, English, Spanish, French, German, Italian, Japanese, Count };
inline constexpr const char *codes[Count] = {"pt", "en", "es", "fr", "de", "it", "ja"};
inline constexpr const char *names[Count] = {"Português (Brasil)", "English", "Español", "Français", "Deutsch", "Italiano", "日本語"};

inline int from_code(std::string_view code) {
	for (int i = 0; i < Count; i++) if (code == codes[i]) return i;
	return English;
}

/* Sorted by English text. Keep printf placeholders in order in every translation. */
struct Entry { std::string_view key; const char *text[Count]; };
inline constexpr Entry catalog[] = {
#define MENU_TEXT(en, pt, es, fr, de, it, ja) {en, {pt, en, es, fr, de, it, ja}},
#include "menu_text.inc"
#undef MENU_TEXT
};

inline const char *text(int language, const char *key) {
	if (!key || !*key || language == English) return key;
	auto end = catalog + sizeof catalog / sizeof catalog[0];
	auto entry = std::lower_bound(catalog, end, std::string_view(key),
		[](const Entry &item, std::string_view value) { return item.key < value; });
	return entry != end && entry->key == key ? entry->text[language] : key;
}
}

#endif
