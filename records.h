#ifndef _RECORDS_H_
#define _RECORDS_H_

#include <stdbool.h>
#include <stdint.h>

/*  Own one descriptor per kind of record. Allocate each exactly once, in
    unconditional startup order: that order determines the EEPROM layout.
    Initialize the NVM peripheral before loading or storing. No registry.

    The first byte belongs to both of us. Pick a field whose maximum value
    is <= 126, or put a reserved zero byte first and use headerMax = 0.
    We borrow bit 7 for wear leveling. All other bytes are opaque; initialize
    even padding before saving because we compare the entire object.
*/
typedef struct {
    uint16_t address;
    uint8_t size;
    uint8_t copies;
    uint8_t headerMax;
} record_t;

// Allocate 2..255 slots of 1..255 bytes each, starting at EEPROM offset zero.
// Invalid arguments or insufficient space return false and disable this record.
bool record_init(record_t *record, uint16_t size, uint16_t copies, uint16_t headerMax);

// No committed record? Return false and leave the caller's defaults alone.
bool load_record(const record_t *record, void *destination);

// Reject an invalid header or disabled record. Unchanged data succeeds without
// writing. A true result isn't readback verification of the physical EEPROM.
bool store_record(const record_t *record, const void *source);

#endif /* _RECORDS_H_ */
