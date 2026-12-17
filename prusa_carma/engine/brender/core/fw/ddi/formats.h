/*
 * Copyright (c) 1993-1995 Argonaut Technologies Limited. All rights reserved.
 *
 * $Id: formats.h 1.4 1998/09/21 14:50:54 johng Exp $
 * $Locker: $
 *
 * All the geometry formats understood by the renderer
 * This internal format is being generally release to remove the need for
 * for duplicate copies of model data when accessing is required.
 */
#ifndef _FORMATS_H_
#define _FORMATS_H_

// This was for restricting our evaluation version.
#if EVAL
#define PAD_SIZE (2048-32)
#endif

/**
 ** Generic vertex structure used for geometry formats
 **/
#if 0
struct fmt_vertex {
	br_vector3 p;			/* Point in model space				*/
	br_vector2 map;			/* Mapping coordinates				*/
	br_vector3 n;			/* Surface normal at vertex			*/
#if EVAL
	br_int_8 _pad[PAD_SIZE];
#endif
};

struct fmt_vertex_x {
	br_vector3_x p;			/* Point in model space				*/
	br_vector2_x map;		/* Mapping coordinates				*/
	br_vector3_x n;		    /* Surface normal at vertex			*/
#if EVAL
	br_int_8 _pad[PAD_SIZE];
#endif
};

struct fmt_vertex_f {
	br_vector3_f p;			/* Point in model space				*/
	br_vector2_f map;		/* Mapping coordinates				*/
	br_vector3_f n;		    /* Surface normal at vertex			*/
#if EVAL
	br_int_8 _pad[PAD_SIZE];
#endif
};
/**
 ** Version 1.1 prepared model format
 **/
struct v11face {
	br_uint_16 vertices[3];		/* Vertices around face 		            */
	br_uint_16 edges[3];		/* Edges around face			            */
    br_vector4 eqn;             /* Plane equation as a 4 vector (Nx,Ny,Nz,D)*/
};

struct v11face_x {
	br_uint_16 vertices[3];		/* Vertices around face 		            */
	br_uint_16 edges[3];		/* Edges around face			            */
    br_vector4_x eqn;           /* Plane equation as a 4 vector (Nx,Ny,Nz,D)*/
};

struct v11face_f {
	br_uint_16 vertices[3];		/* Vertices around face 		            */
	br_uint_16 edges[3];		/* Edges around face			            */
    br_vector4_f eqn;           /* Plane equation as a 4 vector (Nx,Ny,Nz,D)*/
};
#endif

#if defined(PRUSA_CARMA) && !defined(CARMA_FLOAT_NORMALS)
/*
 * PRUSA_CARMA: prepared vertex normals packed into bytes (a unit normal times 127, v[3]
 * unused): 4 bytes instead of 12 a vertex in the flash data (HANDOFF.md, phase C). The group's
 * normal pointer is NULL then; prepmesh.c packs, softrend unpacks (CARMA_UNPACK_NORMAL).
 */
#define CARMA_PACKED_NORMALS 1
typedef struct carma_normal8 {
	br_int_8 v[4];
} carma_normal8;
#define CARMA_UNPACK_NORMAL(out, p) do { \
	(out)->v[0] = (p)->v[0] * (1.0f / 127.0f); \
	(out)->v[1] = (p)->v[1] * (1.0f / 127.0f); \
	(out)->v[2] = (p)->v[2] * (1.0f / 127.0f); \
	} while (0)
#endif

// This groups together all the faces with the same material.
struct v11group {
	void *stored;					/* Group material (or NULL) 			*/

//	struct v11face *faces;  	 	/* faces in group						*/
	br_vector3_u16 *vertex_numbers;
	br_vector3_u16 *edges;
	br_vector4 * eqn;
    br_colour *face_colours;   		/* Colour for geometry				    */
    br_uint_16 *face_user;          /* Per face user data                   */
	br_uint_8 *face_flags;			/* Per face flags                       */

//	struct fmt_vertex *vertices;	/* vertices in group					*/
	br_vector3 * position;
	br_vector2 * map;
	br_vector3 * normal;
    br_colour *vertex_colours;   	/* Colour for geometry				    */
    br_uint_16 *vertex_user;        /* Per vertex user data                 */

	br_uint_16 nfaces;				/* Number of faces in this group		*/
	br_uint_16 nvertices;			/* Number of vertices in this group		*/
	br_uint_16 nedges;				/* Number of edges in this group		*/
#ifdef PRUSA_CARMA
	br_uint_16 carma_flags;			/* CARMA_GROUPF_* (in what was padding)	*/
#endif

	// jeff: Added to avoid 64 bit issues in Carmageddon packing a br_material*
	// into the br_colour `face_colours`. eek ;)
	void* user;
#ifdef CARMA_PACKED_NORMALS
	carma_normal8 *normal8;			/* the normals packed (normal is NULL) */
#endif
};

#ifdef PRUSA_CARMA
/*
 * A compacted model's group (prepmesh.c BrModelCompactPrepared) may hold its UVs in 16 bits: its
 * map then points at a carma_map16 and carma_flags has CARMA_GROUPF_MAP16. u = off[0] +
 * uv[v][0] / CARMA_MAP16_ONE: whole repeats in off, a step of 1/512 of a repeat (exact in float).
 * Readers go through carma_group_map() (Dethrace's collision) or softrend's CARMA_VM.
 */
#define CARMA_GROUPF_MAP16 0x0001
#define CARMA_MAP16_ONE 512
typedef struct carma_map16 {
	br_int_16 off[2];
	br_uint_16 uv[][2];
} carma_map16;

/*
 * Its positions likewise (CARMA_GROUPF_POS16, position points at a carma_pos16): x = (off[0] +
 * p[v][0]) / CARMA_POS16_ONE, one grid of 1/512 of a unit for every group, so groups and models
 * that share a vertex put it on the same point (no cracks); exact in float. Readers go through
 * carma_group_pos() or softrend's CARMA_VP. The model's bounds grow by two steps (prepmesh.c).
 */
#define CARMA_GROUPF_POS16 0x0002
#define CARMA_POS16_ONE 512
typedef struct carma_pos16 {
	br_int_32 off[3];
	br_uint_16 p[][3];
} carma_pos16;

/* vertex v's position as floats: the group's own, or unpacked into tmp */
static inline br_vector3 *carma_group_pos(const struct v11group *g, int v, br_vector3 *tmp)
{
	const carma_pos16 *m;

	if (!(g->carma_flags & CARMA_GROUPF_POS16))
		return &g->position[v];
	m = (const carma_pos16 *)g->position;
	tmp->v[0] = (br_scalar)(m->off[0] + m->p[v][0]) * (1.0f / CARMA_POS16_ONE);
	tmp->v[1] = (br_scalar)(m->off[1] + m->p[v][1]) * (1.0f / CARMA_POS16_ONE);
	tmp->v[2] = (br_scalar)(m->off[2] + m->p[v][2]) * (1.0f / CARMA_POS16_ONE);
	return tmp;
}

/* vertex v's UV as floats: the group's own, or unpacked into tmp */
static inline br_vector2 *carma_group_map(const struct v11group *g, int v, br_vector2 *tmp)
{
	const carma_map16 *m;

	if (!(g->carma_flags & CARMA_GROUPF_MAP16))
		return &g->map[v];
	m = (const carma_map16 *)g->map;
	tmp->v[0] = (br_scalar)m->off[0] + (br_scalar)m->uv[v][0] * (1.0f / CARMA_MAP16_ONE);
	tmp->v[1] = (br_scalar)m->off[1] + (br_scalar)m->uv[v][1] * (1.0f / CARMA_MAP16_ONE);
	return tmp;
}
#endif

#if 0
struct v11group_x {
	void *stored;					/* Group material (or NULL) 			*/

	struct v11face_x *faces;	 	/* faces in group						*/
    br_colour *face_colours;   		/* Colour for geometry				    */
    br_uint_16 *face_user;   		/* Per face user data                   */
	br_uint_8 *face_flags;			/* Per face flags                       */

	struct fmt_vertex_x *vertices;	/* vertices in group					*/
    br_colour *vertex_colours;   	/* Colour for geometry				    */
    br_uint_16 *vertex_user;       	/* Per vertex user data                 */

	br_uint_16 nfaces;				/* Number of faces in this group		*/
	br_uint_16 nvertices;			/* Number of vertices in this group		*/
	br_uint_16 nedges;				/* Number of edges in this group		*/
};

struct v11group_f {
	void *stored;					/* Group material (or NULL) 			*/

	struct v11face_f *faces;	 	/* faces in group						*/
    br_colour *face_colours;   		/* Colour for geometry				    */
    br_uint_16 *face_user;   		/* Per face user data                   */
	br_uint_8 *face_flags;			/* Per face flags                       */

	struct fmt_vertex_f *vertices;	/* vertices in group					*/
    br_colour *vertex_colours;   	/* Colour for geometry				    */
    br_uint_16 *vertex_user;        /* Per vertex user data                 */

	br_uint_16 nfaces;				/* Number of faces in this group		*/
	br_uint_16 nvertices;			/* Number of vertices in this group		*/
	br_uint_16 nedges;				/* Number of edges in this group		*/
};
#endif
struct v11model {
	br_size_t size;
	br_uint_32 flags;
	br_uint_16 ngroups;
	br_vector3 pivot;

	struct v11group *groups;

	br_bounds bounds;
	br_scalar radius;
        br_vector3 centre;
        br_scalar centred_radius;
};

#if 0
struct v11model_x {
	br_size_t size;
	br_uint_32 flags;
	br_uint_16 ngroups;
	br_vector3_x pivot;

	struct v11group_x *groups;

	br_bounds3_x bounds;
	br_fixed_ls radius;
        br_vector3_x centre;
        br_fixed_ls centred_radius;
};

struct v11model_f {
	br_size_t size;
	br_uint_32 flags;
	br_uint_16 ngroups;
	br_vector3_f pivot;

	struct v11group_f *groups;

	br_bounds3_f bounds;
	float radius;
        br_vector3_f centre;
        float centred_radius;
};
#endif
#endif
