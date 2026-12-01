#include <stdint.h>
#include <string.h>
#include <stdbool.h>

int drop_count = 0;
int i = 0;
char cur_sentence[82];

const char *nmea_sentence(void)
{
    return cur_sentence;
}

bool nmea_feed_byte(uint8_t byte)
{
    // overflow occurs at i > 81
    // drop the sentence and continue
    if (i > 81)
    {
        drop_count += 1;
        i = 0;
        return false;
    }

    // check for '\r', and skip it
    // occurs at the end of some lines, and we don't want it
    if (byte == '\r')
    {
        return false;
    }

    // '\n' means end of sentence, so this IS the end of a sentence
    if (byte == '\n')
    {
        cur_sentence[i] = '\0';
        i = 0;
        return true;
    }

    // otherwise we're not at the end, so continue
    cur_sentence[i] = byte;
    i++;
    return false;
}
