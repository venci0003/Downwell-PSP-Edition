#include <stdio.h>
int main(void){ double d[] = {0.7, 0.05, 0.99, 0.6, 0.125, -1.2, -0.5, 0.2, 0.4, 0.5, 2.5, 5.0}; float f[] = {0.7f, 0.05f, 0.99f, 0.6f, 0.125f, -1.2f, -0.5f, 0.2f, 0.4f, 0.5f, 2.5f, 5.0f};
 for (int i=0;i<12;i++) printf("%g: %s\n", d[i], (float)d[i]==f[i]?"same":"DIFFERENT"); return 0; }
