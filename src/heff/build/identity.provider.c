#ifndef HEFF_COMPILER_IDENTITY
#define HEFF_COMPILER_IDENTITY ""
#endif

static V heff_provider_identity(V p, V k) {
  switch (heff_tag_of(p)) {
  case TAG_CompilerIdentity: {
    V f = heff_dup(heff_field(p, 0));
    heff_drop(p);
    V x = heff_answer(f, heff_str_text(HEFF_COMPILER_IDENTITY));
    return heff_tail(k, 1, &x);
  }
  default:
    heff_fail("not an operation of identity");
    return 0;
  }
}
