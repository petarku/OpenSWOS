/*
 * Amiga SWOS RE Project
 * SWOS Amiga C/68000 Reversed by Ben Baker (https://github.com/benbaker76)
 * SWOS DOS Reversed by Zlatko Karakaš (https://github.com/zlatkok)
 */
#ifndef RESLOAD_H
#define RESLOAD_H

typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;
typedef signed short int16_t;
typedef signed int int32_t;

/* --- Initialization / cleanup --- */
void SafeStart(void);
void DetachOSDisplay(void);
void LoadDosLibrary(void);
void CloseDosLibrary(void);
void ExitToDos(void);
uint8_t *AllocMemAny(uint32_t _size);

/* --- Hardware helpers --- */
void FixSnoopBug(void);
void FixMemoryRoutine(void);
uint8_t KBHook(void);

/* --- RobNorthenLoader C implementation (called via asm bridge) --- */
uint32_t RobNorthenLoader_C(uint32_t cmd, uint32_t arg1, uint8_t *name, uint8_t *buf);

/* Amiga: a file written in pieces, `n` bytes at `offset` (0 creates it): a save larger than any
 * free block (save_format_json.c). 0 ok. */
int32_t Resload_SaveFilePart(uint8_t *name, const uint8_t *src, uint32_t n, uint32_t offset);

#endif /* RESLOAD_H */
