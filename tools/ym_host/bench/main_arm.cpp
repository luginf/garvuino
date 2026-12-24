// Calls the core: warm up 2000 samples, then N more. Run under qemu-arm to count instructions.
#include <stdio.h>
#include <stdlib.h>
extern "C" void bench_init(int, int); extern "C" int bench_run(int);
int main(int argc, char **argv) { bench_init(atoi(argv[1]), atoi(argv[3])); bench_run(2000); printf("MARK\n"); fflush(stdout); int a = bench_run(atoi(argv[2])); printf("%d\n", a); }
