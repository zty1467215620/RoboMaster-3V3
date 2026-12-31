#include <assert.h>
#include "dr16.h"

int main(void)
{
    unsigned char packet[18] = {0};
    int32_t out[6];
    const unsigned input[] = {364, 1024, 1684, 999};
    for (unsigned i = 0; i < 4; ++i)
        for (unsigned j = 0; j < 11; ++j)
            packet[(i*11+j)/8] |= ((input[i]>>j)&1) << ((i*11+j)%8);
    packet[5] |= 0x90;
    assert(dr16_decode(packet, out));
    for (unsigned i = 0; i < 4; ++i) assert(out[i] == (int32_t)input[i]-1024);
    assert(out[4] == 1 && out[5] == 2);
    packet[5] &= 15;
    assert(!dr16_decode(packet, out));
    return 0;
}
