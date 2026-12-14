/* Hello world for the Model:Samples' CPU (ColdFire MCF54415, -mcpu=54418), built freestanding
 * with the same flags elekloader's model_samples profile uses. run_hello.py runs it in unicorn. */
static const char msg[] = "hello, modded-samples";

/* 64-bit multiply and divide, so libgcc links and runs too. */
unsigned long long scale(unsigned long long a, unsigned b) { return a * b / 3u; }

int hello(char *out)
{
    int sum = 0, i;
    for (i = 0; msg[i]; i++) {
        out[i] = msg[i];
        sum += (unsigned char)msg[i] * (i + 1);
    }
    out[i] = 0;
    return sum + (int)scale(1000000007ull, 9u);
}
