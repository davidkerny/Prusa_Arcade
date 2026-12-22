/*
 * Copyright (c) 1993-1995 Argonaut Technologies Limited. All rights reserved.
 *
 * $Id: v1model.c 1.8 1998/07/21 11:35:57 jon Exp $
 * $Locker: $
 *
 * Support routines for rendering models
 */
#include <stddef.h>
#include <string.h>

#include "drv.h"
#include "shortcut.h"
#include "brassert.h"

#include "vecifns.h"

#include "timing.h"

#ifdef PRUSA_CARMA
#include "carma_port.h" /* carma_mem_is_readonly() */
#endif

BR_RCS_ID("$Id: v1model.c 1.8 1998/07/21 11:35:57 jon Exp $");


#ifdef PRUSA_CARMA
/* What V1Faces_ScratchAllocate() asks for, for a group of this size drawn as faces */
br_size_t carma_scratch_need(int nvertices, int nfaces)
{
	return SCRATCH_ALIGN(nvertices * sizeof(*rend.vertex_counts)) +
		SCRATCH_ALIGN(nfaces * sizeof(*rend.temp_faces)) +
		SCRATCH_ALIGN(nvertices * sizeof(*rend.temp_vertices)) + SCRATCH_BOUNDARY;
}
#endif

static void GEOMETRY_CALL V1Faces_ScratchAllocate(struct br_geometry *self, struct br_renderer *renderer)
{
	char *sp;
	br_size_t scratch_size;

	/*
	 * Scratch space
	 */
	scratch_size  = SCRATCH_ALIGN(rend.nvertices * sizeof(*rend.vertex_counts));
	scratch_size += SCRATCH_ALIGN(rend.nfaces    * sizeof(*rend.temp_faces));
	scratch_size += SCRATCH_ALIGN(rend.nvertices * sizeof(*rend.temp_vertices));

	if(rend.block->type == BRT_LINE)
		scratch_size += SCRATCH_ALIGN(rend.nedges * sizeof(*rend.edge_flags));

	if(rend.block->type == BRT_POINT)
		scratch_size += SCRATCH_ALIGN(rend.nvertices * sizeof(*rend.vertex_flags));

	if(renderer->state.hidden.type == BRT_BUCKET_SORT &&
		(renderer->state.hidden.divert == BRT_ALL ||
		 renderer->state.hidden.divert == BRT_BLENDED && rend.block->flags & BR_PRIMF_BLENDED))

		scratch_size += SCRATCH_ALIGN(rend.nvertices * sizeof(*rend.vertex_heap_pointers));

	rend.scratch = BrScratchAllocate(scratch_size+SCRATCH_BOUNDARY);
#ifdef CARMA_SCRATCH_STATS
	{
		/* the biggest group drawn sizes the scratch (port/host_probe.c reports it) */
		extern br_size_t carma_scratch_max;
		extern int carma_scratch_max_vertices, carma_scratch_max_faces;
		extern const void *carma_scratch_max_model;
		if (scratch_size > carma_scratch_max) {
			carma_scratch_max = scratch_size;
			carma_scratch_max_vertices = rend.nvertices;
			carma_scratch_max_faces = rend.nfaces;
			carma_scratch_max_model = rend.v11model;
		}
	}
#endif

	/*
	 * Allocate common scratch areas
	 */
	sp = rend.scratch;

	rend.vertex_counts = (void *)sp;
	sp += SCRATCH_ALIGN(rend.nvertices * sizeof(*rend.vertex_counts));

	rend.temp_faces = (void *)sp;
	sp += SCRATCH_ALIGN(rend.nfaces * sizeof(*rend.temp_faces));

	rend.temp_vertices = (void *)sp;
	sp += SCRATCH_ALIGN(rend.nvertices * sizeof(*rend.temp_vertices));

	/*
	 * Allocate optional scratch areas (edge and vertex flags)
	 */
	if(rend.block->type == BRT_LINE) {
		rend.edge_flags = (void *)sp;
		sp += SCRATCH_ALIGN(rend.nedges * sizeof(*rend.edge_flags));
		memset(rend.edge_flags, 0, rend.nedges * sizeof(*rend.edge_flags));

		/*
		 * edge 0 is never rendererd (used for internal edges)
		 */
		rend.edge_flags[0] = 1;
	}

	if(rend.block->type == BRT_POINT) {
		rend.vertex_flags = (void *)sp;
		sp += SCRATCH_ALIGN(rend.nvertices * sizeof(*rend.vertex_flags));
		memset(rend.vertex_flags,0,rend.nvertices * sizeof(*rend.vertex_flags));
	}

	if(renderer->state.hidden.type == BRT_BUCKET_SORT &&
		(renderer->state.hidden.divert == BRT_ALL ||
		 renderer->state.hidden.divert == BRT_BLENDED && rend.block->flags & BR_PRIMF_BLENDED)) {

		rend.vertex_heap_pointers = (void *)sp;
		sp += SCRATCH_ALIGN(rend.nvertices * sizeof(*rend.vertex_heap_pointers));
		memset(rend.vertex_heap_pointers,0,rend.nvertices * sizeof(*rend.vertex_heap_pointers));
	}

	/*
	 * Clear vertex counts
	 */
	memset(rend.vertex_counts,0,(rend.nvertices * sizeof(*rend.vertex_counts)));
}

#ifdef PRUSA_CARMA
/*
 * In a loop over the faces: fp_vertices at face f's three vertex numbers, brought into fv if the
 * group has them in bytes (formats.h CARMA_GROUPF_FACE8)
 */
#define CARMA_FACE_BUFFER br_uint_16 fv[1][3];
#define CARMA_LOAD_FACE(f) \
	if(rend.face_vertices8 != NULL) { \
		fv[0][0] = rend.face_vertices8[f][0]; \
		fv[0][1] = rend.face_vertices8[f][1]; \
		fv[0][2] = rend.face_vertices8[f][2]; \
		fp_vertices = fv; \
	}
#else
#define CARMA_FACE_BUFFER
#define CARMA_LOAD_FACE(f)
#endif

/*
 * Pre Culling operations
 */
#ifndef V1Face_CullNone
static void GEOMETRY_CALL V1Face_CullNone(struct br_geometry *self, struct br_renderer *renderer)
{
	int f;
	br_uint_16 (*fp_vertices)[3] = rend.face_vertices;
	CARMA_FACE_BUFFER
	struct temp_face *tfp = rend.temp_faces;

	/*
	 * Assume all faces are visible
	 */
	for(f=0; f < rend.nfaces; f++, fp_vertices++, tfp++) {
		CARMA_LOAD_FACE(f)
		tfp->flag = TFF_VISIBLE;

		rend.vertex_counts[(*fp_vertices)[0]]++;
		rend.vertex_counts[(*fp_vertices)[1]]++;
		rend.vertex_counts[(*fp_vertices)[2]]++;
	}

//        rend.nvisible_faces = rend.nfaces;
}
#endif

#ifndef V1Face_OS_CullNone
static void GEOMETRY_CALL V1Face_OS_CullNone(struct br_geometry *self, struct br_renderer *renderer)
{
	int f;
	struct temp_face *tfp = rend.temp_faces;

	/*
	 * Assume all faces are visible
	 */
	for(f=0; f < rend.nfaces; f++, tfp++)
		tfp->flag = TFF_VISIBLE;

	/*
	 * Assume all vertices are visible (and that vertex counts are bytes)
	 */
	memset(rend.vertex_counts,1,rend.nvertices);

//        rend.nvisible_faces = rend.nfaces;
}
#endif

#ifdef PRUSA_CARMA
/*
 * The culls below for a group that stores no planes (formats.h CARMA_GROUPF_NO_EQN; its
 * positions are on the 16-bit grid): the side of a face the eye is on is the sign of
 * (v1 - v0) x (v2 - v0) . (eye - v0), what the stored plane gives as n . eye - d but for the
 * length. Worked out on the grid, where the edges are exact.
 */
static void carma_cull(br_boolean two_sided, br_boolean perspective)
{
	const carma_pos16 *m = rend.vertex_pos16;
	br_uint_16 (*fp_vertices)[3] = rend.face_vertices;
	struct temp_face *tfp = rend.temp_faces;
	br_scalar ex = scache.eye_m.v[0], ey = scache.eye_m.v[1], ez = scache.eye_m.v[2];
	int f,df;
	CARMA_FACE_BUFFER

	if(perspective) {
		ex = ex * CARMA_POS16_ONE - (br_scalar)m->off[0];
		ey = ey * CARMA_POS16_ONE - (br_scalar)m->off[1];
		ez = ez * CARMA_POS16_ONE - (br_scalar)m->off[2];
	}

	for(f=0; f < rend.nfaces; f++, fp_vertices++, tfp++) {
		CARMA_LOAD_FACE(f)
		int v0 = (*fp_vertices)[0], v1 = (*fp_vertices)[1], v2 = (*fp_vertices)[2];
		int x = m->p[v0][0], y = m->p[v0][1], z = m->p[v0][2];
		br_scalar ax = (br_scalar)(m->p[v1][0] - x), ay = (br_scalar)(m->p[v1][1] - y), az = (br_scalar)(m->p[v1][2] - z);
		br_scalar bx = (br_scalar)(m->p[v2][0] - x), by = (br_scalar)(m->p[v2][1] - y), bz = (br_scalar)(m->p[v2][2] - z);
		br_scalar nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
		br_scalar side;

		if(perspective)
			side = nx * (ex - (br_scalar)x) + ny * (ey - (br_scalar)y) + nz * (ez - (br_scalar)z);
		else
			side = nx * ex + ny * ey + nz * ez;

		tfp->flag = TFF_VISIBLE;

		if(two_sided) {
			df = TVDIR_FRONT;

			if(side < S0) {
				tfp->flag |= TFF_REVERSED;
				df = TVDIR_BACK;
			}

			rend.temp_vertices[v0].flags |= df;
			rend.temp_vertices[v1].flags |= df;
			rend.temp_vertices[v2].flags |= df;
		} else if(side < S0) {
			tfp->flag = 0;
			continue;
		}

		rend.vertex_counts[v0]++;
		rend.vertex_counts[v1]++;
		rend.vertex_counts[v2]++;
	}
}
#define CARMA_CULL(two_sided, perspective) \
	if(rend.face_eqn == NULL) { \
		carma_cull((two_sided), (perspective)); \
		return; \
	}
#else
#define CARMA_CULL(two_sided, perspective)
#endif

#ifndef V1Face_CullOneSidedPerspective
static void GEOMETRY_CALL V1Face_CullOneSidedPerspective(struct br_geometry *self, struct br_renderer *renderer)
{
	int f,n;
	br_uint_16 (*fp_vertices)[3] = rend.face_vertices;
	br_vector4 *fp_eqn = rend.face_eqn;
	CARMA_FACE_BUFFER
	struct temp_face *tfp = rend.temp_faces;

	CARMA_CULL(BR_FALSE, BR_TRUE)

//        rend.nvisible_faces = 0;

 	for(f=0,n=0; f < rend.nfaces; f++, fp_vertices++, fp_eqn++, tfp++) {
		CARMA_LOAD_FACE(f)

		/*
		 * if Plane_Eqn . Eye <= 0, face is away from eye
		 */
		if(BrVector3Dot((br_vector3 *)fp_eqn,&scache.eye_m) < fp_eqn->v[3]) {
			tfp->flag = 0;
			continue;
		}

		tfp->flag = TFF_VISIBLE;

		rend.vertex_counts[(*fp_vertices)[0]]++;
		rend.vertex_counts[(*fp_vertices)[1]]++;
		rend.vertex_counts[(*fp_vertices)[2]]++;

//                rend.nvisible_faces++;
	}
}
#endif

#ifndef V1Face_OS_CullOneSidedPerspective
#define V1Face_OS_CullOneSidedPerspective V1Face_CullOneSidedPerspective
#endif

#ifndef V1Face_CullOneSidedParallel
static void GEOMETRY_CALL V1Face_CullOneSidedParallel(struct br_geometry *self, struct br_renderer *renderer)
{
	int f,n;
	br_uint_16 (*fp_vertices)[3] = rend.face_vertices;
	br_vector4 *fp_eqn = rend.face_eqn;
	CARMA_FACE_BUFFER
	struct temp_face *tfp = rend.temp_faces;

	CARMA_CULL(BR_FALSE, BR_FALSE)

//        rend.nvisible_faces = 0;

 	for(f=0,n=0; f < rend.nfaces; f++, fp_vertices++, fp_eqn++, tfp++) {
		CARMA_LOAD_FACE(f)

		/*
		 * if Plane_Eqn . Eye <= 0, face is away from eye
		 */
		if(BrVector3Dot((br_vector3 *)fp_eqn,&scache.eye_m) < S0) {
			tfp->flag = 0;
			continue;
		}

		tfp->flag = TFF_VISIBLE;

		rend.vertex_counts[(*fp_vertices)[0]]++;
		rend.vertex_counts[(*fp_vertices)[1]]++;
		rend.vertex_counts[(*fp_vertices)[2]]++;

//                rend.nvisible_faces++;
	}
}
#endif

#ifndef V1Face_OS_CullOneSidedParallel
#define V1Face_OS_CullOneSidedParallel V1Face_CullOneSidedParallel
#endif

#ifndef V1Face_CullTwoSidedPerspective
static void GEOMETRY_CALL V1Face_CullTwoSidedPerspective(struct br_geometry *self, struct br_renderer *renderer)
{
	int f,df;
	br_uint_16 (*fp_vertices)[3] = rend.face_vertices;
	br_vector4 *fp_eqn = rend.face_eqn;
	CARMA_FACE_BUFFER
	struct temp_face *tfp = rend.temp_faces;

	CARMA_CULL(BR_TRUE, BR_TRUE)

	for(f=0; f < rend.nfaces; f++, fp_vertices++, fp_eqn++, tfp++) {
		CARMA_LOAD_FACE(f)

		tfp->flag = TFF_VISIBLE;
		df = TVDIR_FRONT;

		/*
		 * if Plane_Eqn . Eye <= 0, face is away from eye
		 */
		if(BrVector3Dot((br_vector3 *)fp_eqn,&scache.eye_m) < fp_eqn->v[3]) {
			tfp->flag |= TFF_REVERSED;
			df = TVDIR_BACK;
		}

		rend.vertex_counts[(*fp_vertices)[0]]++;
		rend.vertex_counts[(*fp_vertices)[1]]++;
		rend.vertex_counts[(*fp_vertices)[2]]++;

		rend.temp_vertices[(*fp_vertices)[0]].flags |= df;
		rend.temp_vertices[(*fp_vertices)[1]].flags |= df;
		rend.temp_vertices[(*fp_vertices)[2]].flags |= df;
	}

//        rend.nvisible_faces = rend.nfaces;
}
#endif

#ifndef V1Face_OS_CullTwoSidedPerspective
#define V1Face_OS_CullTwoSidedPerspective V1Face_CullTwoSidedPerspective
#endif

#ifndef V1Face_CullTwoSidedParallel
static void GEOMETRY_CALL V1Face_CullTwoSidedParallel(struct br_geometry *self, struct br_renderer *renderer)
{
	int f,df;
	br_uint_16 (*fp_vertices)[3] = rend.face_vertices;
	br_vector4 *fp_eqn = rend.face_eqn;
	CARMA_FACE_BUFFER
	struct temp_face *tfp = rend.temp_faces;

	CARMA_CULL(BR_TRUE, BR_FALSE)

	for(f=0; f < rend.nfaces; f++, fp_vertices++, fp_eqn++, tfp++) {
		CARMA_LOAD_FACE(f)

		tfp->flag = TFF_VISIBLE;
		df = TVDIR_FRONT;

		/*
		 * if Plane_Eqn . Eye <= 0, face is away from eye
		 */
		if(BrVector3Dot((br_vector3 *)fp_eqn,&scache.eye_m) < S0) {
			tfp->flag |= TFF_REVERSED;
			df = TVDIR_BACK;
		}

		rend.vertex_counts[(*fp_vertices)[0]]++;
		rend.vertex_counts[(*fp_vertices)[1]]++;
		rend.vertex_counts[(*fp_vertices)[2]]++;

		rend.temp_vertices[(*fp_vertices)[0]].flags |= df;
		rend.temp_vertices[(*fp_vertices)[1]].flags |= df;
		rend.temp_vertices[(*fp_vertices)[2]].flags |= df;
	}

//        rend.nvisible_faces = rend.nfaces;
}
#endif

#ifndef V1Face_OS_CullTwoSidedParallel
#define V1Face_OS_CullTwoSidedParallel V1Face_CullTwoSidedParallel
#endif

#ifndef V1Face_CullOneSided
static void GEOMETRY_CALL V1Face_CullOneSided(struct br_geometry *self, struct br_renderer *renderer)
{
	switch(renderer->state.matrix.view_to_screen_hint) {
	case BRT_PERSPECTIVE:
		V1Face_CullOneSidedPerspective(self, renderer);
		break;

	case BRT_PARALLEL:
		V1Face_CullOneSidedParallel(self, renderer);
		break;

	default:
		V1Face_CullNone(self, renderer);
		break;
	}
}
#endif


// Special case handling for Pentium Pro
// #if BASED_FLOAT
// #ifndef V1Face_CullOneSided_P6
// static void GEOMETRY_CALL V1Face_CullOneSided_P6(struct br_geometry *self, struct br_renderer *renderer)
// {
// 	switch(renderer->state.matrix.view_to_screen_hint) {
// 	case BRT_PERSPECTIVE:
// 		V1Face_CullOneSidedPerspective_P6(self, renderer);
// 		break;

// 	case BRT_PARALLEL:
// 		V1Face_CullOneSidedParallel(self, renderer);
// 		break;

// 	default:
// 		V1Face_CullNone(self, renderer);
// 		break;
// 	}
// }
// #endif
// #endif

#ifndef V1Face_OS_CullOneSided
static void GEOMETRY_CALL V1Face_OS_CullOneSided(struct br_geometry *self, struct br_renderer *renderer)
{
	switch(renderer->state.matrix.view_to_screen_hint) {
	case BRT_PERSPECTIVE:
		V1Face_OS_CullOneSidedPerspective(self, renderer);
		break;

	case BRT_PARALLEL:
		V1Face_OS_CullOneSidedParallel(self, renderer);
		break;

	default:
		V1Face_OS_CullNone(self, renderer);
		break;
	}
}
#endif

#ifndef V1Face_CullTwoSided
static void GEOMETRY_CALL V1Face_CullTwoSided(struct br_geometry *self, struct br_renderer *renderer)
{
	switch(renderer->state.matrix.view_to_screen_hint) {
	case BRT_PERSPECTIVE:
		V1Face_CullTwoSidedPerspective(self, renderer);
		break;

	case BRT_PARALLEL:
		V1Face_CullTwoSidedParallel(self, renderer);
		break;

	default:
		V1Face_CullNone(self, renderer);
		break;
	}
}
#endif

#ifndef V1Face_OS_CullTwoSided
static void GEOMETRY_CALL V1Face_OS_CullTwoSided(struct br_geometry *self, struct br_renderer *renderer)
{
	switch(renderer->state.matrix.view_to_screen_hint) {
	case BRT_PERSPECTIVE:
		V1Face_OS_CullTwoSidedPerspective(self, renderer);
		break;

	case BRT_PARALLEL:
		V1Face_OS_CullTwoSidedParallel(self, renderer);
		break;

	default:
		V1Face_OS_CullNone(self, renderer);
		break;
	}
}
#endif

/*
 * Do per face work - find all the faces that are on screen
 */
#ifndef V1Face_Outcode
static void GEOMETRY_CALL V1Face_Outcode(struct br_geometry *self, struct br_renderer *renderer)
{
	int f;
	br_uint_16 (*fp_vertices)[3] = rend.face_vertices;
	CARMA_FACE_BUFFER
	struct temp_face *tfp = rend.temp_faces;
	br_uint_32 combined_codes;

	rend.faces_clipped = BR_FALSE;

	for(f=0; f < rend.nfaces; f++,fp_vertices++,tfp++) {

		if(!tfp->flag)
			continue;
		CARMA_LOAD_FACE(f)

		/*
		 * Work out AND/OR of outcodes
		 */
		combined_codes = rend.temp_vertices[(*fp_vertices)[0]].flags |
						 rend.temp_vertices[(*fp_vertices)[1]].flags |
						 rend.temp_vertices[(*fp_vertices)[2]].flags;
		/*
		 * If completely of one edge of view volume (by outcodes)
		 *	mark as not visible
		 *	continue
		 */
		if((combined_codes & OUTCODES_NOT) != OUTCODES_NOT) {
//                        rend.nvisible_faces--;

			tfp->flag = 0;

			rend.vertex_counts[(*fp_vertices)[0]]--;
			rend.vertex_counts[(*fp_vertices)[1]]--;
			rend.vertex_counts[(*fp_vertices)[2]]--;
			continue;
		}

		/*
		 * If any outcode is set - mark as needing clipping and remember combined codes
		 */
  		if(combined_codes & OUTCODES_ALL) {
			tfp->flag |= TFF_CLIPPED;
			tfp->codes = (br_uint_16)(combined_codes & OUTCODES_ALL);
			rend.faces_clipped = BR_TRUE;
		}
	}
}
#endif

#ifndef V1Face_Render
static void GEOMETRY_CALL V1Face_Render(struct br_geometry *self, struct br_renderer *renderer)
{
	br_uint_16 (*fp_vertices)[3] = rend.face_vertices;
	br_uint_16 (*fp_edges)[3] = rend.face_edges;
	br_vector4 *fp_eqn = rend.face_eqn;
	CARMA_FACE_BUFFER
	struct temp_face *tfp = rend.temp_faces;
	int f;
	brp_block * unclipped = renderer->state.cache.face_blocks_onscreen[renderer->state.cache.nface_blocks_onscreen].chain;
	brp_block * clipped  = renderer->state.cache.face_blocks[renderer->state.cache.nface_blocks].chain;

	rend.prelit_colours = rend.face_colours;

	/*
	 * Go through each face in loop
	 */
	for(f=0; f < rend.nfaces; f++,fp_vertices++, fp_edges++, CARMA_NEXT_EQN(fp_eqn), tfp++) {

		if(!(tfp->flag & TFF_VISIBLE))
			continue;

		rend.current_index = f;
		CARMA_LOAD_FACE(f)

		if(tfp->flag & TFF_CLIPPED) {
			clipped->render(clipped,
				rend.temp_vertices+(*fp_vertices)[0],
				rend.temp_vertices+(*fp_vertices)[1],
				rend.temp_vertices+(*fp_vertices)[2], (br_uint_16 *)fp_vertices, (br_uint_16 *)fp_edges, fp_eqn, tfp);
		} else {
			unclipped->render(unclipped,
				rend.temp_vertices+(*fp_vertices)[0],
				rend.temp_vertices+(*fp_vertices)[1],
				rend.temp_vertices+(*fp_vertices)[2], (br_uint_16 *)fp_vertices, (br_uint_16 *)fp_edges, fp_eqn, tfp);
		}
	}
}
#endif

#ifndef V1Face_OS_Render
void GEOMETRY_CALL V1Face_OS_Render(struct br_geometry *self, struct br_renderer *renderer)
{
	br_uint_16 (*fp_vertices)[3] = rend.face_vertices;
	br_uint_16 (*fp_edges)[3] = rend.face_edges;
	br_vector4 *fp_eqn = rend.face_eqn;
	CARMA_FACE_BUFFER
	struct temp_face *tfp = rend.temp_faces;
	int f;
	brp_block * unclipped = renderer->state.cache.face_blocks_onscreen[renderer->state.cache.nface_blocks_onscreen].chain;

	rend.prelit_colours = rend.face_colours;

	/*
	 * Go through each face in loop
	 */
	for(f=0; f < rend.nfaces; f++,fp_vertices++, fp_edges++, CARMA_NEXT_EQN(fp_eqn), tfp++) {
		if(tfp->flag & TFF_VISIBLE) {

			rend.current_index = f;
			CARMA_LOAD_FACE(f)

#if 1
			unclipped->render(unclipped,
				rend.temp_vertices+(*fp_vertices)[0],
				rend.temp_vertices+(*fp_vertices)[1],
				rend.temp_vertices+(*fp_vertices)[2],
				(br_uint_16 *)fp_vertices, (br_uint_16 *)fp_edges, fp_eqn, tfp);

			//return;
#endif
		}
	}
}
#endif

#ifndef V1Face_OSV_Render
void GEOMETRY_CALL V1Face_OSV_Render(struct br_geometry *self, struct br_renderer *renderer)
{
	br_uint_16 (*fp_vertices)[3] = rend.face_vertices;
	br_uint_16 (*fp_edges)[3] = rend.face_edges;
	br_vector4 *fp_eqn = rend.face_eqn;
	CARMA_FACE_BUFFER
	struct temp_face *tfp = rend.temp_faces;
	int f;
	brp_block * unclipped = renderer->state.cache.face_blocks_onscreen[renderer->state.cache.nface_blocks_onscreen].chain;

	rend.prelit_colours = rend.face_colours;

	/*
	 * Go through each face in loop
	 */
	for(f=0; f < rend.nfaces; f++,fp_vertices++, fp_edges++, CARMA_NEXT_EQN(fp_eqn), tfp++) {

		rend.current_index = f;
		CARMA_LOAD_FACE(f)

		unclipped->render(unclipped,
			rend.temp_vertices+(*fp_vertices)[0],
			rend.temp_vertices+(*fp_vertices)[1],
			rend.temp_vertices+(*fp_vertices)[2],
			(br_uint_16 *)fp_vertices, (br_uint_16 *)fp_edges, fp_eqn, tfp);
	}
}
#endif

#if BASED_FIXED
#define CONVERT_MASK_OTHER convert_mask_f
#endif

#if BASED_FLOAT
#define CONVERT_MASK_OTHER convert_mask_x
#endif

/*
 * Select initial culling operations
 */
static void GEOMETRY_CALL V1Faces_GeometryFnsCull(struct br_renderer *renderer)
{
	GeometryFunctionAdd(renderer, Vertex_ClearFlags);
	if(renderer->state.cull.type == BRT_TWO_SIDED)
		GeometryFunctionOnScreenAdd(renderer, Vertex_ClearFlags);

	switch(renderer->state.cull.type) {
	case BRT_ONE_SIDED:
// #if BASED_FLOAT
// 		if (renderer->device->hostInfo.processor_type == BRT_INTEL_PENTIUM_PRO)
// 			GeometryFunctionAdd(renderer, V1Face_CullOneSided_P6);
// 		else
// #endif
		GeometryFunctionAdd(renderer, V1Face_CullOneSided);
		GeometryFunctionOnScreenAdd(renderer, V1Face_OS_CullOneSided);
		break;

	case BRT_TWO_SIDED:
		GeometryFunctionAdd(renderer, V1Face_CullTwoSided);
		GeometryFunctionOnScreenAdd(renderer, V1Face_OS_CullTwoSided);
		break;

	default:
		GeometryFunctionAdd(renderer, V1Face_CullNone);
		GeometryFunctionOnScreenAdd(renderer, V1Face_OS_CullNone);
		break;
	}
}

/*
 * Generate a function to replicate constant values to all vertices
 */

static void GEOMETRY_CALL AddReplicateConstant(struct br_geometry *self, struct br_renderer *renderer)
{
   	if(rend.block->constant_mask == (1 << C_I)) {
		PrimBlockAddBoth(renderer, (brp_render_fn *)OpTriangleReplicateConstantI);
	} else if(rend.block->constant_mask == ((1 << C_R)|(1 << C_G)|(1 << C_B))) {
		PrimBlockAddBoth(renderer, (brp_render_fn *)OpTriangleReplicateConstantRGB);
	} else {
		PrimBlockAddBoth(renderer, (brp_render_fn *)OpTriangleReplicateConstant);
	}
}

/*
 * Generate the cached lists of geometry and per-face functions
 */
static void GEOMETRY_CALL V1Faces_GeometryFnsUpdate(struct br_geometry *self, struct br_renderer *renderer, br_boolean divert)
{
	/*
	 * Reset function lists
	 */
	GeometryFunctionReset(renderer);
	PrimBlockReset(renderer);

	/*
	 * Initially sharing of vertices in the primitive heap is allowed if no constant components are
	 * stored there
	 */
	renderer->state.cache.share_vertex_0 = rend.block->constant_components == 0;
	renderer->state.cache.share_other_vertices = !(rend.block->flags & BR_PRIMF_CONST_DUPLICATE);

	/**
	 ** Geometry operations
	 **/

	/*
	 * Setup
	 */
	GeometryFunctionBothAdd(renderer, V1Faces_ScratchAllocate);

	/*
	 * Model space Culling
	 */
	V1Faces_GeometryFnsCull(renderer);

	/*
	 * Vertex transform project, outcodes, bounds, & lighting
	 */
	VertexGeometryFns(renderer, V1Face_Outcode);

	/*
	 * Rendering
	 */
	GeometryFunctionAdd(renderer, V1Face_Render);

	if(renderer->state.cull.type == BRT_ONE_SIDED)
		GeometryFunctionOnScreenAdd(renderer, V1Face_OS_Render);
	else
		GeometryFunctionOnScreenAdd(renderer, V1Face_OSV_Render);

	/*
	 * Clean up
	 */
	GeometryFunctionBothAdd(renderer, ScratchFree);

	/**
	 ** Generate primitive output chain
	 **/

	/*
	 * Divert primitives to order table if required
	 */
	if(divert) {
#if BASED_FLOAT
		if(rend.block->convert_mask_i || rend.block->convert_mask_x) {
#endif
#if BASED_FIXED
		if ((rend.block->constant_components | rend.block->vertex_components) & CM_Q?
			rend.block->convert_mask_i || (rend.block->convert_mask_f & ~(1 << C_Q)) || (rend.block->convert_mask_x & (1 << C_Q)):
			rend.block->convert_mask_i || rend.block->convert_mask_f) {
#endif
			switch(rend.block->type) {
			case BRT_POINT:
				PrimBlockAddBoth(renderer, (brp_render_fn *)OpHeapAddPointConvert);
				break;
			case BRT_LINE:
				PrimBlockAddBoth(renderer, (brp_render_fn *)OpHeapAddLineConvert);
				break;
			case BRT_TRIANGLE:
				PrimBlockAddBoth(renderer, (brp_render_fn *)OpHeapAddTriangleConvert);
				break;
			default:
				break;
			}
		} else {
			switch(rend.block->type) {
			case BRT_POINT:
				PrimBlockAddBoth(renderer, (brp_render_fn *)OpHeapAddPoint);
				break;
			case BRT_LINE:
				PrimBlockAddBoth(renderer, (brp_render_fn *)OpHeapAddLine);
				break;
			case BRT_TRIANGLE:
				PrimBlockAddBoth(renderer, (brp_render_fn *)OpHeapAddTriangle);
				break;
			default:
				break;
			}
		}
	} else {

		/*
		 * Convertion of parameters
		 */
#if BASED_FLOAT
		if(rend.block->convert_mask_i || rend.block->convert_mask_x) {
#endif
#if BASED_FIXED
		if ((rend.block->constant_components | rend.block->vertex_components) & CM_Q?
			rend.block->convert_mask_i || (rend.block->convert_mask_f & ~(1 << C_Q)) || (rend.block->convert_mask_x & (1 << C_Q)):
			rend.block->convert_mask_i || rend.block->convert_mask_f) {
#endif
			switch(rend.block->type) {
			case BRT_POINT:
				PrimBlockAddBoth(renderer, (brp_render_fn *)RenderConvert1);
				break;
			case BRT_LINE:
				PrimBlockAddBoth(renderer, (brp_render_fn *)RenderConvert2);
				break;
			case BRT_TRIANGLE:
				PrimBlockAddBoth(renderer, (brp_render_fn *)RenderConvert3);
				break;
			default:
				break;
			}
		}
	}

	/*
	 * Clipping and constant parameter evalation, and optional fragmentation of triangles into lines or points
	 */
	switch(rend.block->type) {
	case BRT_POINT:
		PrimBlockAdd(renderer, (brp_render_fn *)OpTriangleToPoints);
		PrimBlockOnScreenAdd(renderer, (brp_render_fn *)OpTriangleToPoints_OS);

		if(renderer->state.cache.nconstant_fns) {
			AddReplicateConstant(self, renderer);
			if(renderer->state.cull.type == BRT_TWO_SIDED)
				PrimBlockAddBoth(renderer, (brp_render_fn *)OpTriangleTwoSidedConstantSurf);
			else
				PrimBlockAddBoth(renderer, (brp_render_fn *)OpTriangleConstantSurf);
		}
		break;

	case BRT_LINE:

		PrimBlockAdd(renderer, (brp_render_fn *)OpLineClip);
		PrimBlockAddBoth(renderer, (brp_render_fn *)OpTriangleToLines);

		if(renderer->state.cache.nconstant_fns) {
			AddReplicateConstant(self, renderer);

			if(renderer->state.cull.type == BRT_TWO_SIDED)
				PrimBlockAddBoth(renderer, (brp_render_fn *)OpTriangleTwoSidedConstantSurf);
			else
				PrimBlockAddBoth(renderer, (brp_render_fn *)OpTriangleConstantSurf);
		}
		break;

	case BRT_TRIANGLE:

		if(renderer->state.cache.nconstant_fns) {
			if(rend.block->flags & BR_PRIMF_CONST_DUPLICATE)
				AddReplicateConstant(self, renderer);

			PrimBlockAdd(renderer, (brp_render_fn *)OpTriangleClipConstantSurf);

			if(renderer->state.cull.type == BRT_TWO_SIDED)
				PrimBlockOnScreenAdd(renderer, (brp_render_fn *)OpTriangleTwoSidedConstantSurf);
			else
				PrimBlockOnScreenAdd(renderer, (brp_render_fn *)OpTriangleConstantSurf);
		} else
		   PrimBlockAdd(renderer, (brp_render_fn *)OpTriangleClip);

        /*
         * Optional subdivision if the primitive requests it
         */
        if(rend.block->flags & BR_PRIMF_SUBDIVIDE) {
    		PrimBlockAdd(renderer, (brp_render_fn *)OpTriangleSubdivide);
	    	PrimBlockOnScreenAdd(renderer, (brp_render_fn *)OpTriangleSubdivideOnScreen);
			SubdivideSetThreshold(rend.block->subdivide_tolerance);
        }
		break;

	default:
		break;
	}

	/*
	 * Two-sided relighting of vertices
	 */
	if((renderer->state.cull.type == BRT_TWO_SIDED) && renderer->state.cache.nvertex_fns)
	   PrimBlockAddBoth(renderer, (brp_render_fn *)OpTriangleRelightTwoSided);

	/*
	 * Environment wrapping fixup
	 */
	if((renderer->state.surface.mapping_source == BRT_ENVIRONMENT_INFINITE)||
	   (renderer->state.surface.mapping_source == BRT_ENVIRONMENT_LOCAL))
	   PrimBlockAddBoth(renderer, (brp_render_fn *)OpTriangleMappingWrapFix);

	/*
	 * Quad based texture mapping
	 */
	if(renderer->state.surface.mapping_source == BRT_QUAD) {

		PrimBlockAddBoth(renderer, (brp_render_fn *)OpTriangleMapQuad);

		/*
		 * Sharing of vertices is not possible once they have been quad mapped
		 */
		renderer->state.cache.share_vertex_0 = BR_FALSE;
		renderer->state.cache.share_other_vertices = BR_FALSE;
	}

	/*
	 * Update cache comparison info.
	 */
	renderer->state.cache.format = self;
}


#ifdef PRUSA_CARMA_PRIM_STATS
/*
 * The PC test: whether the surface reads what the group does not have (formats.h
 * CARMA_GROUPF_NO_NORMALS, CARMA_GROUPF_NO_MAP)
 */
static void carma_check_group(struct br_renderer *renderer)
{
	extern int printf(const char *, ...);
	int i;

	for (i = 0; i < renderer->state.cache.nvertex_fns; i++) {
		surface_fn *fn = renderer->state.cache.vertex_fns[i];

		if ((rend.group->carma_flags & CARMA_GROUPF_NO_NORMALS) &&
			(fn == SurfaceIndexLit || fn == SurfaceColourLit || fn == SurfaceColourLitPrelit ||
			fn == SurfaceMapEnvironmentLocal || fn == SurfaceMapEnvironmentInfinite))
			printf("*** a model's group without normals is drawn with them\n");
		if ((rend.group->carma_flags & CARMA_GROUPF_NO_MAP) && i == 0 &&
			((rend.block->vertex_components | rend.block->constant_components) & (CM_U | CM_V)))
			printf("*** a model's group without UVs is drawn with a texture\n");
	}
}
#endif

#ifdef PRUSA_CARMA
/* a field that a compacted model's short groups lack (formats.h CARMA_SHORT_GROUP) */
#define CARMA_LONG_GROUP(field, none) (model->groups != NULL ? group->field : (none))
#else
#define CARMA_LONG_GROUP(field, none) (group->field)
#endif

static br_error V1Model_Render
		(struct br_geometry *self, struct br_renderer *renderer, struct v11model *model,
		struct br_renderer_state_stored *default_state,
		br_token type, br_boolean on_screen)
{
	int i,g;
	struct br_renderer_state_stored *state;
	br_error r;
	br_boolean z_sort, z_sort_blended, divert;

	/*
	 */
	CheckPrimitiveState(renderer);

	/*
	 * Remember current renderer and format in use
	 */
	rend.geometry = self;
	rend.renderer = renderer;

	rend.v11model = model;

	/*
	 * Make local copy of bounds
	 */
	scache.min = renderer->state.bounds.min;
	scache.max = renderer->state.bounds.max;

	/*
	 * Do per-scene and per-model updates if necessary
	 */
	if(!scache.valid_per_scene) {
		StaticCacheUpdate_PerScene(renderer);
		scache.valid_per_scene = BR_TRUE;
	}

	if(!scache.valid_per_model) {
		StaticCacheUpdate_PerModel(renderer);
		scache.valid_per_model = BR_TRUE;
	}

	/*
	 * Go through each group
	 */
	for(g=0; g < model->ngroups; g++) {
#ifdef PRUSA_CARMA
		const struct v11group *group = carma_group(model, g);
#else
		struct v11group *group = &model->groups[g];
#endif
#if 1
		rend.face_vertices = (br_uint_16 (*)[3])group->vertex_numbers;
		rend.face_edges = (br_uint_16 (*)[3])CARMA_LONG_GROUP(edges, NULL);
		rend.face_eqn = CARMA_LONG_GROUP(eqn, NULL);
#ifdef PRUSA_CARMA
		rend.group = group;
		rend.face_vertices8 = group->carma_flags & CARMA_GROUPF_FACE8 ?
			(const br_uint_8 (*)[3])group->vertex_numbers : NULL;
#endif
#else
		rend.faces = NULL;//group->faces;
#endif
#if 1
		rend.vertex_p = group->position;
#ifdef PRUSA_CARMA
		if (group->carma_flags & CARMA_GROUPF_POS16) {
			rend.vertex_p = NULL;
			rend.vertex_pos16 = (carma_pos16 *)group->position;
		} else {
			rend.vertex_pos16 = NULL;
		}
		if (group->carma_flags & CARMA_GROUPF_MAP16) {
			rend.vertex_map = NULL;
			rend.vertex_map16 = (carma_map16 *)group->map;
		} else {
			rend.vertex_map = group->map;
			rend.vertex_map16 = NULL;
		}
#else
		rend.vertex_map = group->map;
#endif
		rend.vertex_n = CARMA_LONG_GROUP(normal, NULL);
#ifdef CARMA_PACKED_NORMALS
		rend.vertex_n8 = CARMA_LONG_GROUP(normal8, NULL);
#endif
#else
		rend.vertices = NULL;//group->vertices;
#endif
		rend.face_colours = CARMA_LONG_GROUP(face_colours, (br_colour *)carma_zero_colours);
		rend.vertex_colours = CARMA_LONG_GROUP(vertex_colours, (br_colour *)carma_zero_colours);
		rend.face_flags = CARMA_LONG_GROUP(face_flags, (br_uint_8 *)carma_zero_colours);
		rend.nfaces = group->nfaces;
		rend.nvertices = group->nvertices;
		rend.nedges = group->nedges;

		/*
	 	 * Restore state for group
		 */
		state = group->stored?group->stored:default_state;

		if(state)
			RendererStateRestore(renderer, state, (br_uint_32)BR_STATE_ALL);

		/*
		 * Synchronise with primitives library
		 */

		z_sort = (renderer->state.hidden.type == BRT_BUCKET_SORT &&
				 renderer->state.hidden.divert == BRT_ALL &&
				 renderer->state.hidden.order_table != NULL &&
				 scache.valid_primitive_heap);

		z_sort_blended = (renderer->state.hidden.type == BRT_BUCKET_SORT &&
				 renderer->state.hidden.divert == BRT_BLENDED &&
				 renderer->state.hidden.order_table != NULL &&
				 scache.valid_primitive_heap);

		r = PrimitiveStateRenderBegin(renderer->state.pstate,
			&rend.block, &rend.block_changed, &rend.range_changed, z_sort, type);

		if(r != BRE_OK)
			return r;

		/*
		 * Invalidate cache if divert status has changed
		 */
		divert = z_sort || z_sort_blended && rend.block->flags & BR_PRIMF_BLENDED;

		if (divert != renderer->state.cache.divert) {

			renderer->state.cache.divert = divert;
			renderer->state.cache.valid = BR_FALSE;
		}

		/*
		 * Calculate working data
		 */

		/*
		 * Merge opacity into alpha byte of colour
		 */
		scache.colour = renderer->state.surface.colour & 0xFFFFFF;
		scache.colour |= (br_uint_32)BrScalarToInt(BR_CONST_MUL(renderer->state.surface.opacity,256)) << 24;

		/*
		 * Make sure base primitive block is hooked up to the right place
		 */
		renderer->state.cache.face_blocks[0].chain = rend.block;
		renderer->state.cache.face_blocks_onscreen[0].chain = rend.block;

		if(rend.block_changed || rend.range_changed || !renderer->state.cache.valid) {

			CacheUpdate(renderer);

			if (rend.block_changed || !renderer->state.cache.valid)
				V1Faces_GeometryFnsUpdate(self, renderer, divert);

			renderer->state.cache.valid = BR_TRUE;
			renderer->state.timestamp_cache = Timestamp();
		}

#ifdef PRUSA_CARMA_PRIM_STATS
		carma_check_group(renderer);
#endif

#if BASED_FIXED
		if(on_screen) {
			scache.scale_x = renderer->state.cache.comp_scales[C_SX];
			scache.scale_y = renderer->state.cache.comp_scales[C_SY];
			scache.scale_z = renderer->state.cache.comp_scales[C_SZ];

			scache.offset_x = renderer->state.cache.comp_offsets[C_SX];
			scache.offset_y = renderer->state.cache.comp_offsets[C_SY];
			scache.offset_z = renderer->state.cache.comp_offsets[C_SZ];

			ModelToViewportUpdate();
		}
#endif
		/*
		 * Invoke the current set of renderer functions on the group
		 */
		if(on_screen) {
			for(i=0; i < renderer->state.cache.ngeometry_fns_onscreen; i++)
				renderer->state.cache.geometry_fns_onscreen[i](self,renderer);
		} else {
			for(i=0; i < renderer->state.cache.ngeometry_fns; i++)
				renderer->state.cache.geometry_fns[i](self,renderer);
		}

		/*
		 * Save any cached state
		 */
		/* PRUSA_CARMA: the renderer's cache goes to a RAM table (sstate.c), a primitive state
		 * in flash is left unwritten: a stored state in flash stays unwritten (HANDOFF.md,
		 * phase C) */
		if(state)
			RendererStateSave(renderer, state, BR_STATE_CACHE);

		/*
		 * Finish with primitives
		 */
		PrimitiveStateRenderEnd(renderer->state.pstate,rend.block);
	}

	/*
	 * Put updated bounds back
	 */
	renderer->state.bounds.min = scache.min;
	renderer->state.bounds.max = scache.max;
	renderer->state.bounds.timestamp = Timestamp();

	return BRE_OK;
}

br_error BR_CMETHOD_DECL(br_geometry_v1_model_soft, render)
		(struct br_geometry *self, struct br_renderer *renderer, struct v11model *model,
		struct br_renderer_state_stored *default_state,
		br_token type)
{
	br_error r;

	r = V1Model_Render(self, renderer, model, default_state, type, BR_FALSE);

	return r;
}

br_error BR_CMETHOD_DECL(br_geometry_v1_model_soft, renderOnScreen)
		(struct br_geometry *self, struct br_renderer *renderer, struct v11model *model,
		struct br_renderer_state_stored *default_state,
		br_token type)
{
	br_error r;

	r = V1Model_Render(self, renderer, model, default_state, type, BR_TRUE);

	return r;
}
