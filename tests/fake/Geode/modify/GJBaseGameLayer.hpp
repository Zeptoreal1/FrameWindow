#pragma once
// each hooked class of the mod becomes a class the test can use: Hooked_<game class>, or the name the mod gives it
#define NP_PICK(a, b, c, ...) c
#define NP_ONE(base) Hooked_##base : public base
#define NP_TWO(name, base) name : public base
#define $modify(...) NP_PICK(__VA_ARGS__, NP_TWO, NP_ONE)(__VA_ARGS__)
