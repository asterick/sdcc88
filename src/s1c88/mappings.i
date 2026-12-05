static const ASM_MAPPING _s1c88_asxxxx_mapping[] = {
    /* We want to prepend the _ */
    { "area", ".area _%s" },
    { "areacode", ".area _%s" },
    { "areadata", ".area _%s" },
    { "areahome", ".area _%s" },
    { "*ixx", "%d (ix)" },
    { "*iyx", "%d (iy)" },
    { "*hl", "(hl)" },
    { "jphl", "jp hl" },
    { "ldahli",
      "ld a, (hl)\n"
      "inc\thl" },
    { "ldahld",
      "ld a, (hl)\n"
      "dec\thl" },
    { "ldahlsp",
      "ld hl, #%d\n"
      "add\thl, sp" },
    { "mems", "(%s)" },
    /* S1C88 __far: the page byte (bits 16-23) of a 24-bit symbol address */
    { "bankimmeds", "#((%s) >> 16)" },
    { "enter",
      "push\tix\n"
      "ld\tix,sp" },
    { "enters",            /* S1C88: no enter helper in the runtime — inline */
      "push\tix\n"
      "ld\tix,sp" },
    { "here", "." },
    { "optsdcc", ".optsdcc" },
    { NULL, NULL }
};

const ASM_MAPPINGS _s1c88_asxxxx = {
    &asm_asxxxx_mapping,
    _s1c88_asxxxx_mapping
};
