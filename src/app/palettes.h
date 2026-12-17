#pragma once
typedef struct {
    const char *name;
    unsigned paper, ink, accent, keyword, type, function, number, string, property, comment;
} Palette;

static const Palette palettes[] = {{"xie", 0xfaf9f6, 0x243136, 0x156a62, 0x873789, 0x156665,
                                    0x215e9a, 0x964020, 0x326923, 0x86460b, 0x556967},
                                   {"Default", 0x191d25, 0xe3e7ed, 0x73daca, 0xc6a0ff, 0x8dd9dd,
                                    0x87baff, 0xffb28b, 0xa5dc93, 0xe7cb81, 0x9ba9bb},
                                   {"Dracula", 0x282a36, 0xf8f8f2, 0x8be9fd, 0xff79c6, 0x8be9fd,
                                    0x50fa7b, 0xbd93f9, 0xf1fa8c, 0xffb86c, 0xa0aacf},
                                   {"Solarized Dark", 0x002b36, 0xeee8d5, 0x56c8b5, 0xd3ce54,
                                    0x53c7bd, 0x69b9ef, 0xeb9b64, 0x8bcbae, 0xe3bb60, 0x93a8ad},
                                   {"Solarized Light", 0xfdf6e3, 0x40575f, 0x006c69, 0x875016,
                                    0x00675e, 0x165f97, 0x9a3718, 0x4e6404, 0x88406e, 0x586763},
                                   {"Nord", 0x2e3440, 0xeceff4, 0x88c0d0, 0xcba3c8, 0x8fbcbb,
                                    0x88c0d0, 0xe8a480, 0xa3be8c, 0xebcb8b, 0xabb7cc},
                                   {"Gruvbox Dark", 0x282828, 0xebdbb2, 0x8ec07c, 0xfb8780,
                                    0xfabd2f, 0x96c6ab, 0xdca2c1, 0xb8bb26, 0xfeaa46, 0xbdae93},
                                   {"Gruvbox Light", 0xfbf1c7, 0x3c3836, 0x426359, 0x9d191d,
                                    0x815208, 0x205b67, 0x823661, 0x4e5f14, 0x8a410a, 0x665c54},
                                   {"GitHub Light", 0xffffff, 0x24292f, 0x0969da, 0xb42335,
                                    0x6639ba, 0x6639ba, 0x0550ae, 0x0a3069, 0x953800, 0x57606a},
                                   {"Gaia Aether", 0x29333e, 0xf2e7cf, 0xe2a9c4, 0xe2a9c4, 0x9ed1c5,
                                    0xe8c88f, 0xf7b875, 0xb8ce90, 0xe5bf8f, 0xabb8c0}};
