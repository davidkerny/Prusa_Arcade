// prusa_duke3d: no radio, no multiplayer. The single-player paths still call these.
#ifndef RADIO_H_
#define RADIO_H_
#include <stdint.h>
#define radioPrintf(...)
#define printRadioEventType(...)
static inline void radioInit(void) {}
static inline void disableComm(void) {}
static inline void enableComm(void) {}
static inline void setRadioTxBlockCallback(void *f) { (void)f; }
static inline int radioGetSubPacket(uint8_t *c, uint8_t *b, int m) { (void)c; (void)b; (void)m; return 0; }
static inline int radioGetAsynchPacket(uint8_t *b, int m) { (void)b; (void)m; return 0; }
static inline int radioSendAsynchPacket(uint8_t *b, int l) { (void)b; (void)l; return 0; }
static inline int radioEnqueueSubPacketForTransmission(uint8_t *b, int l) { (void)b; (void)l; return 0; }
static inline int isRadioTxFifoFull(void) { return 0; }
static inline uint32_t radioComputeCRC32(uint8_t *p, uint32_t l) { (void)p; (void)l; return 0; }
static inline void radioSetConnectionIndex(int i) { (void)i; }
static inline void radioSetNumberOfPeers(int n) { (void)n; }
static inline void radioSetClientId(uint16_t id, uint16_t pan) { (void)id; (void)pan; }
static inline void radioSetChannel(uint8_t c) { (void)c; }
static inline int findConnectionIndexByDestShortAddress(uint16_t a) { (void)a; return -1; }
static inline void setAllowedAddress(int i, uint16_t a) { (void)i; (void)a; }
static inline uint16_t getAllowedAddress(int i) { (void)i; return 0; }
static inline void resetAllowedAddresses(void) {}
#endif
