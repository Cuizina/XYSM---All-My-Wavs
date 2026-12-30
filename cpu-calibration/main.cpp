#include "Speed.h"
#include <cstdio>
int main() { for (int i = 0; i < 3; ++i) { const auto p = Speed::parts(); printf ("SPEED %.2f %.2f %.2f %.2f\n", p[0], p[1], p[2], p[3]); } }
