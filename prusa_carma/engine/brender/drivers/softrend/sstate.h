/*
 * Copyright (c) 1993-1995 Argonaut Technologies Limited. All rights reserved.
 *
 * $Id: sstate.h 1.1 1997/12/10 16:52:41 jon Exp $
 * $Locker: $
 *
 * Stored renderer state
 */
#ifndef _SSTATE_H_
#define _SSTATE_H_

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Parts of state that are stored
 */
#define MASK_STATE_STORED (	MASK_STATE_CULL|\
						  	MASK_STATE_SURFACE|\
						  	MASK_STATE_PRIMITIVE|\
						  	MASK_STATE_CACHE)

/*
 * Private state of geometry format
 */
typedef struct br_renderer_state_stored {
	/*
	 * Dispatch table
	 */
	struct br_renderer_state_stored_dispatch *dispatch;

	/*
	 * Standard object identifier
	 */
	char *identifier;

    /*
     * Pointer to owning device
     */
    struct br_device *device;

	/*
	 * Saved state
	 */

	 /*
	 * Pointer to renderer that this state is asociated with
	 */
	struct br_renderer *renderer;

	/*
	 * mask of valid parts
	 */
	br_uint_32 valid;

	struct state_cull cull;
	struct state_surface surface;
#ifndef PRUSA_CARMA
	struct state_cache cache;

	br_timestamp timestamp_copy_cache;
	br_timestamp timestamp_cache;
#endif
	/* PRUSA_CARMA: the cache is kept in a RAM table instead (sstate.c, CARMA_STORED_CACHES):
	 * 520 of 652 bytes, which a state in flash could never take (HANDOFF.md, phase C) */

	/*
	 * Pointer to primitive specific state
	 */
	struct br_primitive_state *pstate;

} br_renderer_state_stored;

#ifdef __cplusplus
};
#endif
#endif



