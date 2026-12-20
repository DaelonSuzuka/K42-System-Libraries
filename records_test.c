// Replay writes to an EEPROM byte array. A cut means the last byte completed;
// an interrupted physical byte write is not assumed to be atomic or simulated.
#include "records.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t eeprom[1024];
const uint16_t EEPROM_BYTES = sizeof eeprom;
static unsigned wear[sizeof eeprom];
static unsigned writes;
static unsigned limit;

uint8_t internal_eeprom_read(uint16_t address) {
    assert(address < sizeof eeprom);
    return eeprom[address];
}

void internal_eeprom_write(uint16_t address, uint8_t value) {
    assert(address < sizeof eeprom);
    if (writes++ < limit) {
        eeprom[address] = value;
        wear[address]++;
    }
}

static void check_load(const record_t *r, const uint8_t *expected) {
    uint8_t result[255];
    memset(result, 0xa5, sizeof result);
    if (expected) {
        assert(load_record(r, result));
        assert(!memcmp(result, expected, r->size));
    } else {
        assert(!load_record(r, result));
        for (unsigned i = 0; i < r->size; i++)
            assert(result[i] == 0xa5);
    }
}

static void replay_journal(void) {
    record_t flags, other;
    assert(record_init(&flags, 10, 20, 3));
    assert(record_init(&other, 3, 2, 0));
    assert(flags.address == 0 && other.address == 200);
    check_load(&flags, NULL);
    check_load(&other, NULL);

    uint8_t previous[10], data[10], neighbor[3] = {0, 0, 0};
    for (unsigned save = 0; save < 2000; save++) {
        unsigned slot = save % 20;
        unsigned address = slot * 10;
        data[0] = save % 4;
        for (unsigned i = 1; i < sizeof data; i++)
            data[i] = save + i;

        // Save the entire device, not just the slot we expect to be touched.
        uint8_t before[sizeof eeprom];
        memcpy(before, eeprom, sizeof before);
        for (limit = 0; limit <= sizeof data; limit++) {
            memcpy(eeprom, before, sizeof before);
            writes = 0;
            assert(store_record(&flags, data));
            assert(writes == sizeof data);
            if (limit == sizeof data) {
                check_load(&flags, data);
                assert(eeprom[address] == (data[0] | (((save / 20) & 1) << 7)));
                assert(!memcmp(eeprom + address + 1, data + 1, 9));
            } else {
                check_load(&flags, save ? previous : NULL);
                assert(eeprom[address] == before[address]);
            }
            assert(!memcmp(eeprom + 200, before + 200, sizeof eeprom - 200));
        }
        if (save < 60) {
            // All invalid header values during first use and both wrap directions.
            uint8_t committed = eeprom[address];
            for (unsigned h = 0; h < 256; h++) {
                if ((h & 0x7f) <= 3) continue;
                eeprom[address] = h;
                check_load(&flags, save ? previous : NULL);
            }
            eeprom[address] = committed;
        }
        writes = 0;
        assert(store_record(&flags, data) && writes == 0);
        memcpy(previous, data, sizeof data);

        neighbor[2]++;
        assert(store_record(&other, neighbor));
        assert(writes == sizeof neighbor);
        check_load(&other, neighbor);
        check_load(&flags, data);
    }

    memset(wear, 0, sizeof wear);
    for (unsigned i = 0; i < 2000; i++) {
        writes = 0;
        data[9]++;
        assert(store_record(&flags, data));
        assert(writes == 10);
    }
    for (unsigned i = 0; i < sizeof eeprom; i++)
        assert(wear[i] == (i < 200 ? 100 : 0));
    check_load(&other, neighbor);
    puts("22000 cuts, 14880 invalid headers, independent wraps and uniform wear passed");
}

static void check_limits(void) {
    record_t r;
    assert(!record_init(&r, 0, 2, 0));
    assert(!record_init(&r, 256, 2, 0));
    assert(!record_init(&r, 1, 1, 0));
    assert(!record_init(&r, 1, 256, 0));
    assert(!record_init(&r, 1, 2, 127));
    assert(!record_init(&r, 255, 255, 0));
    uint8_t byte = 126;
    writes = 0;
    assert(!store_record(&r, &byte) && !load_record(&r, &byte));
    assert(record_init(&r, 1, 2, 126) && r.address == 206);
    limit = 255;
    for (unsigned i = 0; i < 9; i++) {
        writes = 0;
        byte = 126 - (i & 1);
        assert(store_record(&r, &byte) && writes == 1);
        assert(store_record(&r, &byte) && writes == 1);
        check_load(&r, &byte);
    }
    byte = 127;
    assert(!store_record(&r, &byte) && writes == 1);
    byte = 126;
    check_load(&r, &byte);

    // Fill through the final physical byte; reject the next allocation.
    assert(record_init(&r, 255, 2, 0) && r.address == 208);
    uint8_t large[255] = {0};
    writes = 0;
    assert(store_record(&r, large) && writes == 255);
    check_load(&r, large);
    assert(record_init(&r, 153, 2, 0) && r.address == 718);
    for (unsigned i = 0; i < 3; i++) {
        writes = 0;
        large[152] = i;
        assert(store_record(&r, large) && writes == 153);
        check_load(&r, large);
    }
    assert(eeprom[1023] == 1);
    assert(!record_init(&r, 1, 2, 0));
}

int main(void) {
    memset(eeprom, 0xff, sizeof eeprom);
    replay_journal();
    check_limits();
    return 0;
}
