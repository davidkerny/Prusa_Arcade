// prusa_duke3d: next-hack's i_memory.h, the parts the engine uses. The GRP lives in a virtual
// address space at 0x40000000 (as on the MGM240's SPI flash); only port/duke_port.c reads it.
#ifndef I_MEMORY_H_
#define I_MEMORY_H_
#include <stdint.h>
#define RAM_PTR_BASE    0x20000000UL
#define EXT_FLASH_BASE  0x40000000
#define GRP_ADDRESS     ((uint8_t*)(EXT_FLASH_BASE + 4))
#define FLASH_PAGE_SIZE 8192
#endif
