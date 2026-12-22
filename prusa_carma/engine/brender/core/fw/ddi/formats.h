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
#ifdef PRUSA_CARMA
#include <stddef.h> /* offsetof */
#endif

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
#ifdef PRUSA_CARMA
	/* first the fields a compacted model stores of a group (CARMA_SHORT_GROUP below) */
	void *user;						/* Dethrace: the group's br_material*	*/
	br_vector3_u16 *vertex_numbers;
	br_vector3 *position;
	br_vector2 *map;
	br_uint_16 nfaces;				/* Number of faces in this group		*/
	br_uint_16 nvertices;			/* Number of vertices in this group		*/
	br_uint_16 nedges;				/* Number of edges in this group		*/
	br_uint_16 carma_flags;			/* CARMA_GROUPF_*						*/

	br_vector3_u16 *edges;			/* the first field a compacted model may leave out */
	br_vector4 *eqn;
	br_colour *face_colours;		/* Colour for geometry				    */
	br_uint_16 *face_user;			/* Per face user data                   */
	br_uint_8 *face_flags;			/* Per face flags                       */
	br_vector3 *normal;
	br_colour *vertex_colours;		/* Colour for geometry				    */
	br_uint_16 *vertex_user;		/* Per vertex user data                 */
#ifdef CARMA_PACKED_NORMALS
	carma_normal8 *normal8;			/* the normals packed (normal is NULL) */
#endif
#else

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

	// jeff: Added to avoid 64 bit issues in Carmageddon packing a br_material*
	// into the br_colour `face_colours`. eek ;)
	void* user;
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

/*
 * What nobody reads of a group is not kept: the game marks its groups before it compacts a model
 * (Dethrace's world.c MarkUnreadGroupData). CARMA_GROUPF_NO_NORMALS: never lit smoothly nor
 * environment mapped, so no vertex normals; CARMA_GROUPF_NO_MAP: never textured, so no UVs (they
 * read as zeros). Vertices that differed in nothing else are one then. The PC test checks every
 * group it draws (softrend v1model.c carma_check_group).
 */
#define CARMA_GROUPF_NO_NORMALS 0x0008
#define CARMA_GROUPF_NO_MAP 0x0010

/* vertex v's UV as floats: the group's own, or unpacked into tmp */
static inline br_vector2 *carma_group_map(const struct v11group *g, int v, br_vector2 *tmp)
{
	const carma_map16 *m;

	if (g->carma_flags & CARMA_GROUPF_NO_MAP) {
		tmp->v[0] = tmp->v[1] = 0.0f;
		return tmp;
	}
	if (!(g->carma_flags & CARMA_GROUPF_MAP16))
		return &g->map[v];
	m = (const carma_map16 *)g->map;
	tmp->v[0] = (br_scalar)m->off[0] + (br_scalar)m->uv[v][0] * (1.0f / CARMA_MAP16_ONE);
	tmp->v[1] = (br_scalar)m->off[1] + (br_scalar)m->uv[v][1] * (1.0f / CARMA_MAP16_ONE);
	return tmp;
}

/*
 * The vertex numbers of a compacted group of up to 256 vertices are bytes (CARMA_GROUPF_FACE8,
 * vertex_numbers points at br_uint_8 [3]). Readers go through carma_face_vertex() (Dethrace's
 * collision) or v1model.c's CARMA_LOAD_FACE.
 */
#define CARMA_GROUPF_FACE8 0x0020

/* the number of face f's vertex k */
static inline int carma_face_vertex(const struct v11group *g, int f, int k)
{
	if (g->carma_flags & CARMA_GROUPF_FACE8)
		return ((const br_uint_8 (*)[3])g->vertex_numbers)[f][k];
	return g->vertex_numbers[f].v[k];
}

/*
 * A compacted group whose positions are on the grid stores no plane equations either
 * (CARMA_GROUPF_NO_EQN, eqn is NULL): 16 of a face's 23 bytes. Whoever needs a face's plane
 * works it out of its vertices as BrPlaneEquation() did from the original ones
 * (carma_face_plane(), prepmesh.c): it then goes exactly through the vertices the face is drawn
 * and collided with. Readers go through carma_group_eqn() (Dethrace's collision) or rend.h's
 * CARMA_CONSTANT_EQN (flat lighting); softrend's culling only needs the side of the face the eye
 * is on (v1model.c carma_cull).
 */
#define CARMA_GROUPF_NO_EQN 0x0004
br_vector4 *carma_face_plane(const struct v11group *g, int f, br_vector4 *out);

/* face f's plane equation: the group's own, or worked out into tmp */
static inline br_vector4 *carma_group_eqn(const struct v11group *g, int f, br_vector4 *tmp)
{
	if (!(g->carma_flags & CARMA_GROUPF_NO_EQN))
		return &g->eqn[f];
	return carma_face_plane(g, f, tmp);
}

/*
 * A box in model space as limits on a group's 16-bit positions: collision tests a face's
 * vertices against it first (integers, no plane needed yet), since most faces of a model are
 * nowhere near a car or a ray. With no 16-bit positions the box is not used
 * (carma_face_outside() says no: test the face as upstream does).
 */
typedef struct carma_grid_box {
	br_int_32 lo[3], hi[3];
} carma_grid_box;

/* the box of a ray's points from t_near to t_far, grown by 1/128 of a unit: a point the ray
 * meets a face in, worked out in floats, can lie beside both by their rounding (~1/5000) */
static inline void carma_ray_bounds(const br_vector3 *pos, const br_vector3 *dir, br_scalar t_near,
	br_scalar t_far, br_vector3 *lo, br_vector3 *hi)
{
	int k;

	for (k = 0; k < 3; k++) {
		br_scalar a = pos->v[k] + dir->v[k] * t_near, b = pos->v[k] + dir->v[k] * t_far;

		lo->v[k] = (a < b ? a : b) - BR_SCALAR(1.0 / 128.0);
		hi->v[k] = (a < b ? b : a) + BR_SCALAR(1.0 / 128.0);
	}
}

/* the grid positions p with lo <= p <= hi in model space (exact: a face outside the grid box is
 * outside the box) */
static inline void carma_group_box(const struct v11group *g, const br_vector3 *lo, const br_vector3 *hi,
	carma_grid_box *b)
{
	const carma_pos16 *m = (const carma_pos16 *)g->position;
	int k;

	if (!(g->carma_flags & CARMA_GROUPF_POS16))
		return;
	for (k = 0; k < 3; k++) {
		/* kept in the range of the integers below; a NaN widens the box */
		br_scalar l = lo->v[k] > BR_SCALAR(-3e6) ? lo->v[k] : BR_SCALAR(-3e6);
		br_scalar h = hi->v[k] < BR_SCALAR(3e6) ? hi->v[k] : BR_SCALAR(3e6);
		br_int_32 i;

		l = (l < BR_SCALAR(3e6) ? l : BR_SCALAR(3e6)) * CARMA_POS16_ONE;
		h = (h > BR_SCALAR(-3e6) ? h : BR_SCALAR(-3e6)) * CARMA_POS16_ONE;
		i = (br_int_32)l;
		b->lo[k] = i + (l > (br_scalar)i) - m->off[k];
		i = (br_int_32)h;
		b->hi[k] = i - (h < (br_scalar)i) - m->off[k];
	}
}

/* whether face f lies outside the box: all its vertices beyond the same side of it */
static inline int carma_face_outside(const struct v11group *g, int f, const carma_grid_box *b)
{
	const br_uint_16 (*p)[3] = ((const carma_pos16 *)g->position)->p;
	const br_uint_16 *p0, *p1, *p2;
	int k;

	if (!(g->carma_flags & CARMA_GROUPF_POS16))
		return 0;
	p0 = p[carma_face_vertex(g, f, 0)];
	p1 = p[carma_face_vertex(g, f, 1)];
	p2 = p[carma_face_vertex(g, f, 2)];
	for (k = 0; k < 3; k++) {
		if (p0[k] < b->lo[k] && p1[k] < b->lo[k] && p2[k] < b->lo[k])
			return 1;
		if (p0[k] > b->hi[k] && p1[k] > b->hi[k] && p2[k] > b->hi[k])
			return 1;
	}
	return 0;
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

#ifdef PRUSA_CARMA
/*
 * A compacted model of which no group has planes, normals, colours or face flags stores only the
 * first CARMA_SHORT_GROUP bytes of each group, right behind the struct v11model (28 of 64: most of
 * the track's groups are of a handful of faces). Its groups pointer is NULL, so whoever reads
 * groups[g] of such a model faults at once: a race reads the groups through carma_group(), and of a
 * short one only the fields before edges (the accessors above need no more).
 */
#define CARMA_SHORT_GROUP offsetof(struct v11group, edges)

static inline const struct v11group *carma_group(const struct v11model *m, int g)
{
	if (m->groups != NULL)
		return &m->groups[g];
	return (const struct v11group *)((const char *)(m + 1) + g * CARMA_SHORT_GROUP);
}

/* zeros for the colours and face flags of compacted groups (prepmesh.c) */
extern const br_colour carma_zero_colours[];
#endif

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
