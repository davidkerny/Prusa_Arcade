/*
 * Copyright (c) 1993-1995 Argonaut Technologies Limited. All rights reserved.
 *
 * $Id: prepmesh.c 1.10 1998/10/22 18:41:15 johng Exp $
 * $Locker: $
 *
 * Precompute information for triangle meshes:
 *	Face normals
 *	Vertex normals
 *	Edge numbers
 *	Bounding radius
 */

#include "v1db.h"
#include "vecifns.h"
#include "brassert.h"
#include "shortcut.h"
#include "brmath.h"

#include "formats.h"
#ifdef PRUSA_CARMA
#include "carma_tune.h" /* CARMA_GROUP_VERTICES, CARMA_COMPACT_EQN */
#include <math.h> /* sqrtf */
#endif

#define MODU_FACE_COPY_FLAGS \
	(BR_MODU_FACE_COLOURS|\
	BR_MODU_FACE_EQUATIONS)

#define MODU_VERTEX_COPY_FLAGS \
	(BR_MODU_VERTEX_POSITIONS|\
	BR_MODU_VERTEX_COLOURS|\
	BR_MODU_VERTEX_MAPPING|\
	BR_MODU_VERTEX_NORMALS)


BR_RCS_ID("$Id: prepmesh.c 1.10 1998/10/22 18:41:15 johng Exp $")

/*
 * Temporary structure used whilst processing normals and groups
 */
struct prep_vertex {
			br_vector3 n;
			br_uint_16 v;
			br_uint_16 f;
};


/*
 * Alignment for block in prepared area
 */
#ifdef PRUSA_CARMA
/*
 * 32 is a Pentium cache line; the M4 has no cache and nothing in the prepared data is wider than
 * a pointer: up to 31 bytes a model and array less (flash: HANDOFF.md, phase C)
 */
#define PREP_BOUNDARY sizeof(void *)
#else
#define PREP_BOUNDARY 32
#endif
#define PREP_ALIGN(x) (((x)+(PREP_BOUNDARY-1)) & ~(PREP_BOUNDARY-1))

/*
 * Scratch space for edges - the temporary edge structures are hashed
 * on their first vertex - all similar vertices are the singly linked in
 * a chain
 */
struct pm_temp_edge {
	struct pm_temp_edge  *next; /* next in chain */
	br_uint_16 first;		/* First vertex */
	br_uint_16 last;			/* Last Vertex */
	char other;			/* Edge is used in other direction */
};

static struct pm_temp_edge *pm_edge_table;
static struct pm_temp_edge **pm_edge_hash;

static char *pm_edge_scratch;
static int num_edges = 0;

static int addEdge(br_uint_16 first, br_uint_16 last)
{
	struct pm_temp_edge *tep;

	/*
	 * See if edge exists and can be used in other direction
	 */
	for(tep = pm_edge_hash[last]; tep; tep = tep->next) {

		if(tep->last == first && tep->other == 0) {
			/*
			 * Yup, flag as used and return index
			 */
			tep->other = 1;
			return tep - pm_edge_table;
		}
	}

	/*
	 * Create new edge
	 */
	tep = pm_edge_table + num_edges;

	tep->first = first;
	tep->last = last;
	tep->other = 0;
	tep->next = pm_edge_hash[first];
	pm_edge_hash[first] = tep;

	return num_edges++;
}


/*
 * Build edge references for a group
 */
static void prepareEdges(struct v11group *group, br_model *model)
{
	br_size_t scratch_size;
	br_face *mfp;
//	struct v11face *fp;
	br_vector3_u16 *vertex_numbers;
	br_vector3_u16 *edges;
//	br_vector4 * plane_equation;
#ifdef PRUSA_CARMA
	if (group->edges == NULL) { /* prepared without edges: PrepareGroups */
		group->nedges = 0;
		return;
	}
#endif

	int f;

	scratch_size =
		group->nfaces * 3 * sizeof(*pm_edge_table) +
		group->nvertices * sizeof(*pm_edge_hash);

	pm_edge_scratch = BrScratchAllocate(scratch_size);

	/*
	 * Divvy up scratch area and clear hash pointers
	 */
	pm_edge_hash = (struct pm_temp_edge **)pm_edge_scratch;
	pm_edge_table = (struct pm_temp_edge *)
		(pm_edge_scratch+group->nvertices * sizeof(*pm_edge_hash));

	BrMemSet(pm_edge_hash, 0, group->nvertices * sizeof(*pm_edge_hash));

	/*
	 * Accumulate shared edges from each face
	 */
	num_edges = 0;
//	fp = group->faces;
	vertex_numbers=group->vertex_numbers;
	edges=group->edges;

	for(f = 0; f < group->nfaces; f++, vertex_numbers++,edges++) {
        /*
         * Get a pointer back to original model face
         */
		mfp = model->faces + group->face_user[f];

		if(!(mfp->flags & BR_FACEF_COPLANAR_0))
			edges->v[0] = addEdge(vertex_numbers->v[0],vertex_numbers->v[1])+1;
		else
			edges->v[0] = 0;

		if(!(mfp->flags & BR_FACEF_COPLANAR_1))
			edges->v[1] = addEdge(vertex_numbers->v[1],vertex_numbers->v[2])+1;
		else
			edges->v[1] = 0;

		if(!(mfp->flags & BR_FACEF_COPLANAR_2))
			edges->v[2] = addEdge(vertex_numbers->v[2],vertex_numbers->v[0])+1;
		else
			edges->v[2] = 0;
	}

	group->nedges = num_edges+1;

	BrScratchFree(pm_edge_scratch);
}

/*
 * Build per-face edge indices for each group in a model
 */
void BrPrepareEdges(br_model *model)
{
	int g;
	struct v11model *v11m;

    /*
     * Do nothing if model has not been prepared
     */
	if(model->prepared)
		v11m = model->prepared;
	else
		return;

	for(g=0; g < v11m->ngroups; g++)
		prepareEdges(v11m->groups+g, model);
}

/*
 * Comparison function for qsorting pointers to faces
 */
static br_model *compareModel;
#if defined(PRUSA_CARMA) && CARMA_GROUP_VERTICES
/*
 * prusa_carma (port/carma_tune.h CARMA_GROUP_VERTICES): a group holds at most that many vertices.
 * softrend works a group's vertices out into its scratch buffer (64 B a vertex), so the biggest
 * group drawn sizes that buffer: the player's car has one of 255 vertices, a track model one of
 * 576. Faces get a chunk number within their material (PrepareGroups), and groups split where
 * the material or the chunk changes; a vertex two chunks share is stored in both.
 */
static br_uint_16 *compareChunks; /* per face of compareModel, NULL: no split */
#define FACE_CHUNK(f) (compareChunks ? compareChunks[f] : 0)
/* the same prepared vertex as far as a chunk's count goes: the same vertex and normal */
#define CARMA_SAME_KEY(a, b) ((a)->v == (b)->v && (a)->n.v[0] == (b)->n.v[0] && \
	(a)->n.v[1] == (b)->n.v[1] && (a)->n.v[2] == (b)->n.v[2])
#endif

static int BR_CALLBACK FacesCompare(const void *p1, const void *p2)
{
	const br_face *f1 = *(br_face **)p1, *f2 = *(br_face **)p2;

	if(f1->material > f2->material)
		return 1;
	if(f1->material < f2->material)
		return -1;
#if defined(PRUSA_CARMA) && CARMA_GROUP_VERTICES
	if(FACE_CHUNK(f1 - compareModel->faces) > FACE_CHUNK(f2 - compareModel->faces))
		return 1;
	if(FACE_CHUNK(f1 - compareModel->faces) < FACE_CHUNK(f2 - compareModel->faces))
		return -1;
#endif

	return 0;
}

/*
 * Compare temp vertices by  X,Y,Z
 */

static int BR_CALLBACK TVCompare_XYZ(const void *p1, const void *p2)
{
	const struct prep_vertex *tv1 = *(struct prep_vertex **)p1;
	const struct prep_vertex *tv2 = *(struct prep_vertex **)p2;
	struct br_vertex *v1,*v2;
	int i;

	ASSERT(compareModel != NULL);

	if(tv1->v == tv2->v)
		return 0;

	v1 = compareModel->vertices+tv1->v;
	v2 = compareModel->vertices+tv2->v;

	for(i =0 ; i < 3; i++) {
		if(v1->p.v[i] > v2->p.v[i])
			return 1;
		if(v1->p.v[i] < v2->p.v[i])
			return -1;
	}

	return 0;
}

/*
 * Compare temp vertices by Material, X,Y,Z,U,V Normal
 */

static int BR_CALLBACK TVCompare_MXYZUVN(const void *p1, const void *p2)
{
	const struct prep_vertex *tv1 = *(struct prep_vertex **)p1;
	const struct prep_vertex *tv2 = *(struct prep_vertex **)p2;
	struct br_vertex *v1,*v2;
	int i;

	ASSERT(compareModel != NULL);

	/*
	 * Compare material
	 */
	if(compareModel->faces[tv1->f].material > compareModel->faces[tv2->f].material)
		return 1;
	if(compareModel->faces[tv1->f].material < compareModel->faces[tv2->f].material)
		return -1;
#if defined(PRUSA_CARMA) && CARMA_GROUP_VERTICES
	if(FACE_CHUNK(tv1->f) > FACE_CHUNK(tv2->f))
		return 1;
	if(FACE_CHUNK(tv1->f) < FACE_CHUNK(tv2->f))
		return -1;
#endif

	if(tv1->v != tv2->v) {
		v1 = compareModel->vertices+tv1->v;
		v2 = compareModel->vertices+tv2->v;

		/*
		 * Compare X,Y,Z
		 */
		for(i =0 ; i < 3; i++) {
			if(v1->p.v[i] > v2->p.v[i])
				return 1;
			if(v1->p.v[i] < v2->p.v[i])
				return -1;
		}

		/*
		 * Compare U,V
		 */
		for(i =0 ; i < 2; i++) {
			if(v1->map.v[i] > v2->map.v[i])
				return 1;
			if(v1->map.v[i] < v2->map.v[i])
				return -1;
		}
	}

	/*
	 * Compare Normal
	 */
	for(i =0 ; i < 3; i++) {
		if(tv1->n.v[i] > tv2->n.v[i])
			return 1;
		if(tv1->n.v[i] < tv2->n.v[i])
			return -1;
	}

	return 0;
}

/*
 * Compare temp vertices by material, vertex pointer, Normal
 */
static int BR_CALLBACK TVCompare_MVN(const void *p1, const void *p2)
{
	const struct prep_vertex *tv1 = *(struct prep_vertex **)p1;
	const struct prep_vertex *tv2 = *(struct prep_vertex **)p2;
	int i;

	ASSERT(compareModel != NULL);

   	/*
	 * Compare Material
	 */
	if(compareModel->faces[tv1->f].material > compareModel->faces[tv2->f].material)
		return 1;
	if(compareModel->faces[tv1->f].material < compareModel->faces[tv2->f].material)
		return -1;
#if defined(PRUSA_CARMA) && CARMA_GROUP_VERTICES
	if(FACE_CHUNK(tv1->f) > FACE_CHUNK(tv2->f))
		return 1;
	if(FACE_CHUNK(tv1->f) < FACE_CHUNK(tv2->f))
		return -1;
#endif

	if(tv1->v > tv2->v)
		return 1;
	if(tv1->v < tv2->v)
		return -1;

	/*
	 * Compare Normal
	 */
	for(i =0 ; i < 3; i++) {
		if(tv1->n.v[i] > tv2->n.v[i])
			return 1;
		if(tv1->n.v[i] < tv2->n.v[i])
			return -1;
	}

	return 0;
}

/*
 * Convert a scalar to a fraction, clamping the result to the range (-1,1]
 */
br_fraction BrScalarToFractionClamp(br_scalar s)
{
	if(s <= BR_SCALAR(-1.0))
		return BR_FRACTION(-1.0)+BR_SCALAR_EPSILON;
	else if(s >= BR_SCALAR(1.0))
		return BR_FRACTION(1.0);
	else
		return BrScalarToFraction(s);
}

/*
 * Fill in face normals for all faces
 */
static void PrepareFaceNormals(br_model *model)
{
	br_vertex *vertices = model->vertices;
	br_vector4 v4;
	br_face *fp;
	int f;

	ASSERT(model->faces && model->vertices);

	fp = model->faces;
	for(f=0; f< model->nfaces; f++, fp++) {

		BrPlaneEquation(&v4,
				&vertices[fp->vertices[0]].p,
				&vertices[fp->vertices[1]].p,
				&vertices[fp->vertices[2]].p);

		fp->n.v[0] = BrScalarToFractionClamp(v4.v[0]);
		fp->n.v[1] = BrScalarToFractionClamp(v4.v[1]);
		fp->n.v[2] = BrScalarToFractionClamp(v4.v[2]);
		fp->d = v4.v[3];
	}
}

/*
 * Given a group of temp_vertices that are deemed to be co-incident,
 * accumulate the normals for each vertex by adding all
 * other normals from faces that share at least 1 smoothing group
 */
static void Smoothing(br_model *model, br_scalar crease_limit,
	struct prep_vertex **start, struct prep_vertex **end)
{
	struct prep_vertex **outer, **inner;

	for(outer = start ; outer < end; outer++) {
		for(inner = start ; inner < end; inner++) {
			if((inner == outer) || (model->faces[(*outer)->f].smoothing & model->faces[(*inner)->f].smoothing)) {
				BrVector3Accumulate(&(*outer)->n, &model->faces[(*inner)->f].n);
			}
		}
	}
}

/*
 * Similar as above, but also applies a crease angle between faces
 */
static void SmoothingCreased(br_model *model, br_scalar crease_limit,
	struct prep_vertex **start, struct prep_vertex **end)
{
	br_vector3 o_n;
	struct prep_vertex **outer, **inner;

	for(outer = start ; outer < end; outer++) {
		BrVector3CopyF(&o_n, &model->faces[(*outer)->f].n);
		for(inner = start ; inner < end; inner++) {
			if((inner == outer) || ((model->faces[(*outer)->f].smoothing & model->faces[(*inner)->f].smoothing) &&
                                BrFVector3Dot(&model->faces[(*inner)->f].n, &o_n) > crease_limit)) {
                                        BrVector3Accumulate(&(*outer)->n, &model->faces[(*inner)->f].n);
			}
		}
	}
}

/*
 * Copies info. from a br_vertex to fmt_vertex
 */
#ifdef CARMA_PACKED_NORMALS
/* a unit normal into the packed form (formats.h), rounded to the nearest */
static void carma_pack_normal(carma_normal8 *out, const br_vector3 *n)
{
	int k;
	for (k = 0; k < 3; k++) {
		float f = n->v[k] * 127.0f;
		out->v[k] = (br_int_8)(f < 0 ? f - 0.5f : f + 0.5f);
	}
	out->v[3] = 0;
}
#endif

static void CopyVertex(struct v11group *group, int v, struct prep_vertex *src, br_model *model)
{
	br_vertex *srcv = model->vertices + src->v;
	br_vector3 temp;

	group->position[v].v[0] = srcv->p.v[0] - model->pivot.v[0];
	group->position[v].v[1] = srcv->p.v[1] - model->pivot.v[1];
	group->position[v].v[2] = srcv->p.v[2] - model->pivot.v[2];

	group->map[v] = srcv->map;

#ifdef CARMA_PACKED_NORMALS
	{
		br_vector3 n;
		BrVector3Normalise(&n, &src->n);
		carma_pack_normal(&group->normal8[v], &n);
	}
#else
	BrVector3Normalise(&group->normal[v], &src->n);
#endif

	group->vertex_colours[v] = BR_COLOUR_RGBA(srcv->red, srcv->grn, srcv->blu, srcv->index);

	group->vertex_user[v] = src->v;
}

/*
 * Copies info. from a br_face to v11face
 */
static void CopyFace(struct v11group *group, int f, br_face *src, br_model *model)
{
	group->vertex_numbers[f].v[0] = src->vertices[0];
	group->vertex_numbers[f].v[1] = src->vertices[1];
	group->vertex_numbers[f].v[2] = src->vertices[2];

	group->face_colours[f] = BR_COLOUR_RGBA(src->red, src->grn, src->blu, src->index);

	group->eqn[f].v[0] = BrFractionToScalar(src->n.v[0]);
	group->eqn[f].v[1] = BrFractionToScalar(src->n.v[1]);
	group->eqn[f].v[2] = BrFractionToScalar(src->n.v[2]);
	group->eqn[f].v[3] = src->d;

	group->face_flags[f] = src->flags;

	group->face_user[f] = src - model->faces;
}

/*
 * Convert user's face+vertex meshes into internal face & vertex meshes
 */
#ifdef PRUSA_CARMA
/*
 * The bytes of a prepared model (PrepareGroups()). Edges are only for drawing faces as lines
 * (softrend OpTriangleToLines); the game does that with its one-face line model (init.c
 * InitLineStuff) and nothing bigger: a model of more than 4 faces goes without, 6 bytes a face
 * less (flash: HANDOFF.md, phase C)
 */
#define CARMA_NO_EDGES(nf) ((nf) > 4)

static br_size_t carma_prepared_size(int ng, int nf, int nv)
{
	struct v11group *v11g;

	return PREP_ALIGN(sizeof(struct v11model)) +
		PREP_ALIGN(ng * sizeof(struct v11group)) +
		PREP_ALIGN(nf * sizeof(*v11g->vertex_numbers)) +
		(CARMA_NO_EDGES(nf) ? 0 : PREP_ALIGN(nf * sizeof(*v11g->edges))) +
		PREP_ALIGN(nf * sizeof(*v11g->eqn)) +
		PREP_ALIGN(nv * sizeof(*v11g->position)) +
		PREP_ALIGN(nv * sizeof(*v11g->map)) +
#ifdef CARMA_PACKED_NORMALS
		PREP_ALIGN(nv * sizeof(*v11g->normal8)) +
#else
		PREP_ALIGN(nv * sizeof(*v11g->normal)) +
#endif
		PREP_ALIGN(nf * sizeof(br_colour)) +
		PREP_ALIGN(nv * sizeof(br_colour)) +
		PREP_ALIGN(nf * sizeof(br_uint_8)) +
		nv * sizeof(br_int_16) + nf * sizeof(br_int_16);
}

/*
 * Room for the model's biggest prepared form, before a race: one that changes in every frame (the
 * car's shadow) must not grow in the race's heap (port/printer_view.c carma_race_reserve())
 */
void carma_model_reserve(br_model *model, int ng, int nf, int nv)
{
	const br_size_t size = carma_prepared_size(ng, nf, nv);

	if(model->prepared && ((struct v11model *)(model->prepared))->size < size) {
		BrResFree(model->prepared);
		model->prepared = NULL;
	}
	if(model->prepared == NULL) {
		model->prepared = BrResAllocate(model, size, BR_MEMORY_PREPARED_MODEL);
		memset(model->prepared, 0, sizeof(struct v11model));
		((struct v11model *)(model->prepared))->size = size;
	}
}

/*
 * The most vertices and faces that a group of the registered models has (loading only: the
 * printer's image has no registry)
 */
static br_uint_32 BR_CALLBACK carma_group_count(br_model *model, void *arg)
{
	const struct v11model *m = model->prepared;
	int *most = arg;
	int g;

	for(g = 0; m != NULL && g < m->ngroups; g++) {
		const struct v11group *vg = carma_group(m, g);

		if(vg->nvertices > most[0])
			most[0] = vg->nvertices;
		if(vg->nfaces > most[1])
			most[1] = vg->nfaces;
	}
	return 0;
}

void carma_biggest_group(int *nvertices, int *nfaces)
{
	int most[2] = {0, 0};

	BrModelEnum(NULL, carma_group_count, most);
	*nvertices = most[0];
	*nfaces = most[1];
}
#endif

static void PrepareGroups(br_model *model)
{
	br_qsort_cbfn *vertex_compare_smoothing;
	br_qsort_cbfn *vertex_compare_groups;
	void (*smoothing_fn)(br_model *, br_scalar,struct prep_vertex **, struct prep_vertex **);
	br_size_t block_size;
	struct prep_vertex *temp_verts, *gtvp, **sorted_vertices;
	struct br_face *fp;
	struct br_vertex *vp;
	int g,f,v,i,ntemps,count,nf,nv,ng, old_count;
#ifdef PRUSA_CARMA
	int no_edges;
#endif
	br_scalar crease_limit;
	struct v11model *v11m;
	struct v11group *v11g;
//	struct v11face *v11f;
	br_vector3_u16 *vertex_numbers;
	br_vector3_u16 *edges;
	br_vector4 *eqn;
//	struct fmt_vertex *v11v;
	br_vector3 *position;
	br_vector2 *map;
	br_vector3 *normal;
#ifdef CARMA_PACKED_NORMALS
	carma_normal8 *normal8;
#endif
	br_fvector3 last_n;

    br_colour *v11fcolours, *v11vcolours;
    br_uint_16 *v11fuser, *v11vuser;
    br_uint_8 *v11fflags;
	struct br_face **sorted_faces;
	char *cp;

	/*
	 * Select sorting functions
	 */
	if(model->flags & BR_MODF_DONT_WELD) {
		vertex_compare_smoothing = TVCompare_XYZ;
		vertex_compare_groups = TVCompare_MVN;
	} else {
		vertex_compare_smoothing = TVCompare_XYZ;
		vertex_compare_groups = TVCompare_MXYZUVN;
	}

	/*
	 * Select function for smoothing
	 */
	if(model->flags & BR_MODF_CREASE) {
		crease_limit = BR_COS(model->crease_angle);
		smoothing_fn = SmoothingCreased;
	} else {
		crease_limit = BR_SCALAR(0.0);
		smoothing_fn = Smoothing;
	}

	/*
     * XXX HACK
	 * Use static varable to tell qsort functions which model to use
	 */
	compareModel = model;

	/*
	 * Create a per face vertex table, and a table of pointers
	 * to each element, which is then sorted in various ways
	 *
	 */
	ntemps = model->nfaces * 3;

	block_size = ntemps * (sizeof(*temp_verts) + sizeof(*sorted_vertices)) + model->nfaces * sizeof(sorted_faces);
#if defined(PRUSA_CARMA) && CARMA_GROUP_VERTICES
	block_size += model->nfaces * sizeof(*compareChunks);
#endif
	temp_verts = BrScratchAllocate(block_size);

	BrMemSet(temp_verts, 0, block_size);

	sorted_vertices = (struct prep_vertex **)(temp_verts + ntemps);
	sorted_faces = (struct br_face **)(sorted_vertices + ntemps);
#if defined(PRUSA_CARMA) && CARMA_GROUP_VERTICES
	compareChunks = NULL; /* set once the faces are sorted by material and smoothed */
#endif

	gtvp = temp_verts;
	for(i=0, f = 0, fp = model->faces; f< model->nfaces; f++, fp++) {
		sorted_faces[f] = fp;
		for( v = 0; v < 3; v++, i++, gtvp++) {

			ASSERT(gtvp < temp_verts + model->nfaces*3);

			if (model->flags & BR_MODF_CUSTOM_NORMALS) {
				gtvp->n.v[0] = BrFractionToScalar(model->vertices[fp->vertices[v]].n.v[0]);
				gtvp->n.v[1] = BrFractionToScalar(model->vertices[fp->vertices[v]].n.v[1]);
				gtvp->n.v[2] = BrFractionToScalar(model->vertices[fp->vertices[v]].n.v[2]);
			}

			gtvp->v = fp->vertices[v];
			gtvp->f = f;

			sorted_vertices[i] = gtvp;
		}

		/*
		 * Faces that are not in any smoothing group smooth with all
		 * other faces
		 */
		if (fp->smoothing == 0)
			fp->smoothing = (br_uint_16)~0;
	}

	ASSERT(i == ntemps);
	ASSERT(gtvp == temp_verts + ntemps);

	/*
	 * Sort face pointers by material
	 */
	BrQsort(sorted_faces, model->nfaces, sizeof(*sorted_faces), FacesCompare);

	/*
	 * Propagate normals based on smoothing groups (and creasing)
	 */
	if (!(model->flags & BR_MODF_CUSTOM_NORMALS)) {

		BrQsort(sorted_vertices, ntemps, sizeof(*sorted_vertices),vertex_compare_smoothing);

		for(v=0, i=0; v < ntemps-1; v++) {

			if(vertex_compare_smoothing(sorted_vertices+v,sorted_vertices+v+1)) {
				/*
				 * Process a group of vertices
				 */
				smoothing_fn(model, crease_limit, sorted_vertices+i, sorted_vertices+v+1);
				i = v+1;
			}
		}

		smoothing_fn(model, crease_limit, sorted_vertices+i, sorted_vertices+ntemps);
	}

#if defined(PRUSA_CARMA) && CARMA_GROUP_VERTICES
	/*
	 * Chunks of at most CARMA_GROUP_VERTICES vertices within each material: faces in their
	 * material order, a face's corners counted as distinct by vertex and normal (welding can
	 * only merge more), a new chunk when a face would not fit
	 */
	{
		br_uint_16 *chunks = (br_uint_16 *)(sorted_faces + model->nfaces);
		struct prep_vertex *keys[CARMA_GROUP_VERTICES];
		int nkeys = 0, chunk = 0, c, k, split = 0;

		for(f = 0; f < model->nfaces; f++) {
			struct prep_vertex *corner[3];
			int fresh = 0, fi = sorted_faces[f] - model->faces, dup;

			if(f > 0 && sorted_faces[f]->material != sorted_faces[f-1]->material) {
				nkeys = 0;
				chunk = 0;
			}
			for(c = 0; c < 3; c++) {
				corner[c] = temp_verts + fi * 3 + c;
			}
			for(c = 0; c < 3; c++) {
				dup = 0;
				for(k = 0; k < nkeys && !dup; k++)
					dup = CARMA_SAME_KEY(keys[k], corner[c]);
				for(k = 0; k < c && !dup; k++)
					dup = CARMA_SAME_KEY(corner[k], corner[c]);
				fresh += !dup;
			}
			if(nkeys + fresh > CARMA_GROUP_VERTICES) {
				nkeys = 0;
				chunk++;
				split = 1;
			}
			for(c = 0; c < 3; c++) {
				dup = 0;
				for(k = 0; k < nkeys && !dup; k++)
					dup = CARMA_SAME_KEY(keys[k], corner[c]);
				if(!dup)
					keys[nkeys++] = corner[c];
			}
			chunks[fi] = chunk;
		}
		if(split) {
			compareChunks = chunks;
			BrQsort(sorted_faces, model->nfaces, sizeof(*sorted_faces), FacesCompare);
		}
	}
#endif

	/*
	 * Resort temp. vertices into groups
	 */
	BrQsort(sorted_vertices, ntemps, sizeof(*sorted_vertices),vertex_compare_groups);

	/*
	 * Count distinct vertices in model
	 */
	for(v=0, nv=1; v < ntemps-1; v++)
		if(vertex_compare_groups(sorted_vertices+v,sorted_vertices+v+1))
			nv++;

	/*
	 * Count groups
	 */
	for(f=1, ng=1; f < model->nfaces; f++)
		if(sorted_faces[f]->material != sorted_faces[f-1]->material
#if defined(PRUSA_CARMA) && CARMA_GROUP_VERTICES
			|| FACE_CHUNK(sorted_faces[f] - model->faces) != FACE_CHUNK(sorted_faces[f-1] - model->faces)
#endif
			)
			ng++;

	/*
	 * Prepared data will have same number of faces as input
	 */
	nf = model->nfaces;

	/*
	 * Allocate prepared data area
	 */
#ifdef PRUSA_CARMA
	no_edges = CARMA_NO_EDGES(model->nfaces);
#endif
#ifdef PRUSA_CARMA
	block_size = carma_prepared_size(ng, nf, nv);
#else
	block_size= PREP_ALIGN(sizeof(struct v11model)) +
				PREP_ALIGN(ng * sizeof(struct v11group)) +

				PREP_ALIGN(nf * sizeof(*v11g->vertex_numbers)) +
				PREP_ALIGN(nf * sizeof(*v11g->edges)) +
				PREP_ALIGN(nf * sizeof(*v11g->eqn)) +

				PREP_ALIGN(nv * sizeof(*v11g->position))+
				PREP_ALIGN(nv * sizeof(*v11g->map))+
				PREP_ALIGN(nv * sizeof(*v11g->normal))+

				PREP_ALIGN(nf * sizeof(br_colour)) +
                PREP_ALIGN(nv * sizeof(br_colour)) +
                PREP_ALIGN(nf * sizeof(br_uint_8)) +
				nv * sizeof(br_int_16) + nf * sizeof(br_int_16);
#endif

	if(model->prepared && block_size > ((struct v11model *)(model->prepared))->size) {
		BrResFree(model->prepared);
		model->prepared = NULL;
	}

	if(model->prepared == NULL) {
		model->prepared = BrResAllocate(model, block_size, BR_MEMORY_PREPARED_MODEL);
		((struct v11model *)(model->prepared))->size = block_size;
	}

	cp = model->prepared;

	v11m = (void *)cp; cp+= PREP_ALIGN(sizeof(struct v11model));
	v11g = (void *)cp; cp+= PREP_ALIGN(ng * sizeof(struct v11group));

//	v11f = (void *)cp; cp+= PREP_ALIGN(nf * sizeof(struct v11face));
	vertex_numbers	=	(void *)cp; cp+= PREP_ALIGN(nf * sizeof(*v11g->vertex_numbers));
#ifdef PRUSA_CARMA
	if (no_edges) {
		edges = NULL;
	} else
#endif
	{
	edges			=	(void *)cp; cp+= PREP_ALIGN(nf * sizeof(*v11g->edges));
	}
	eqn				=	(void *)cp; cp+= PREP_ALIGN(nf * sizeof(*v11g->eqn));

//	v11v = (void *)cp; cp+= PREP_ALIGN(nv * sizeof(struct fmt_vertex));
	position	= (void *)cp; cp+= PREP_ALIGN(nv * sizeof(*v11g->position));
	map			= (void *)cp; cp+= PREP_ALIGN(nv * sizeof(*v11g->map));
#ifdef CARMA_PACKED_NORMALS
	normal8		= (void *)cp; cp+= PREP_ALIGN(nv * sizeof(*v11g->normal8));
	normal		= NULL;
#else
	normal		= (void *)cp; cp+= PREP_ALIGN(nv * sizeof(*v11g->normal));
#endif

    v11vcolours = (void *)cp; cp+= PREP_ALIGN(nv * sizeof(br_colour));
	v11fcolours = (void *)cp; cp+= PREP_ALIGN(nf * sizeof(br_colour));

	v11fflags = (void *)cp; cp+= PREP_ALIGN(nf * sizeof(br_uint_8));

    v11vuser = (void *)cp; cp+= nv * sizeof(br_uint_16);
	v11fuser = (void *)cp; cp+= nf * sizeof(br_uint_16);

	v11m->groups = v11g;
	v11m->ngroups = ng;

	/*
	 * Build prepared data
	 */

	/*
	 * Group Faces
	 */
//	v11g[0].faces = v11f;
	v11g[0].vertex_numbers=vertex_numbers;
	v11g[0].edges=edges;
	v11g[0].eqn=eqn;

    v11g[0].face_colours = v11fcolours;
    v11g[0].face_user = v11fuser;

    v11g[0].face_flags = v11fflags;

	v11g[0].stored = sorted_faces[0]->material?sorted_faces[0]->material->stored:NULL;
	v11g[0].nfaces = 0;
#ifdef PRUSA_CARMA
	v11g[0].carma_flags = 0; /* a reused block may hold anything there */
#endif

	for(f=0, g=0; f < model->nfaces-1; f++) {

		CopyFace(v11g+g, v11g[g].nfaces, sorted_faces[f], model);
		v11g[g].nfaces++;

		if(sorted_faces[f]->material != sorted_faces[f+1]->material
#if defined(PRUSA_CARMA) && CARMA_GROUP_VERTICES
			|| FACE_CHUNK(sorted_faces[f] - model->faces) != FACE_CHUNK(sorted_faces[f+1] - model->faces)
#endif
			) {
			g++;
//    		v11g[g].faces = v11f+f+1;
			v11g[g].vertex_numbers=vertex_numbers+f+1;
			v11g[g].edges=edges ? edges+f+1 : NULL;
			v11g[g].eqn=eqn+f+1;

            v11g[g].face_colours = v11fcolours+f+1;
            v11g[g].face_user = v11fuser+f+1;
            v11g[g].face_flags = v11fflags+f+1;

			v11g[g].stored = sorted_faces[f+1]->material?sorted_faces[f+1]->material->stored:NULL;
			v11g[g].nfaces = 0;
#ifdef PRUSA_CARMA
			v11g[g].carma_flags = 0;
#endif
		}
	}

	CopyFace(v11g+g, v11g[g].nfaces, sorted_faces[f], model);
	v11g[g].nfaces++;

	/*
	 * Group Vertices
	 */
//	v11g[0].vertices = v11v;
	v11g[0].position=position;
	v11g[0].map=map;
	v11g[0].normal=normal;
#ifdef CARMA_PACKED_NORMALS
	v11g[0].normal8=normal8;
#endif

	v11g[0].vertex_colours = v11vcolours;
	v11g[0].vertex_user = v11vuser;

	v11g[0].nvertices = 1;
	CopyVertex(v11g, 0, sorted_vertices[0], model);

	if (model->flags & BR_MODF_UPDATEABLE) {

#ifdef CARMA_PACKED_NORMALS
		br_vector3 un;
		CARMA_UNPACK_NORMAL(&un, &v11g[0].normal8[0]);
		last_n.v[0] = BrScalarToFractionClamp(un.v[0]);
		last_n.v[1] = BrScalarToFractionClamp(un.v[1]);
		last_n.v[2] = BrScalarToFractionClamp(un.v[2]);
#else
		last_n.v[0] = BrScalarToFractionClamp(v11g[0].normal[0].v[0]);
		last_n.v[1] = BrScalarToFractionClamp(v11g[0].normal[0].v[1]);
		last_n.v[2] = BrScalarToFractionClamp(v11g[0].normal[0].v[2]);
#endif

		model->vertices[sorted_vertices[0]->v].n = last_n;
	}

	for(v=0, g=0, count=0; v < ntemps-1; v++) {

		if(model->faces[sorted_vertices[v]->f].material !=
			model->faces[sorted_vertices[v+1]->f].material
#if defined(PRUSA_CARMA) && CARMA_GROUP_VERTICES
			|| FACE_CHUNK(sorted_vertices[v]->f) != FACE_CHUNK(sorted_vertices[v+1]->f)
#endif
			) {
            g++;
//			v11g[g].vertices = v11v+count+1;
			v11g[g].position = position+count+1;
			v11g[g].map = map+count+1;
#ifdef CARMA_PACKED_NORMALS
			v11g[g].normal = NULL;
			v11g[g].normal8 = normal8+count+1;
#else
			v11g[g].normal = normal+count+1;
#endif

        	v11g[g].vertex_colours = v11vcolours+count+1;
        	v11g[g].vertex_user = v11vuser+count+1;
			v11g[g].nvertices = 0;
		}

		old_count = count;
		if(vertex_compare_groups(sorted_vertices+v,sorted_vertices+v+1)) {

			count++;
			sorted_vertices[v]->v = count;
			CopyVertex(v11g+g, v11g[g].nvertices, sorted_vertices[v+1], model);

			if (model->flags & BR_MODF_UPDATEABLE) {

#ifdef CARMA_PACKED_NORMALS
				br_vector3 un;
				CARMA_UNPACK_NORMAL(&un, &v11g[g].normal8[v11g[g].nvertices]);
				last_n.v[0] = BrScalarToFractionClamp(un.v[0]);
				last_n.v[1] = BrScalarToFractionClamp(un.v[1]);
				last_n.v[2] = BrScalarToFractionClamp(un.v[2]);
#else
				last_n.v[0] = BrScalarToFractionClamp(v11g[g].normal[v11g[g].nvertices].v[0]);
				last_n.v[1] = BrScalarToFractionClamp(v11g[g].normal[v11g[g].nvertices].v[1]);
				last_n.v[2] = BrScalarToFractionClamp(v11g[g].normal[v11g[g].nvertices].v[2]);
#endif
			}

			v11g[g].nvertices++;
		}

		if (model->flags & BR_MODF_UPDATEABLE)
			model->vertices[sorted_vertices[v+1]->v].n = last_n;

		sorted_vertices[v]->v = old_count;
	}

	sorted_vertices[v]->v = count;

	/*
	 * Attach Faces to vertices
	 */
	for(g=0; g < ng; g++) {
		for(f=0; f < v11g[g].nfaces; f++) {
			i = v11g[g].position - position;
			v = v11g[g].face_user[f] * 3;

			v11g[g].vertex_numbers[f].v[0] = temp_verts[v+0].v - i;
			v11g[g].vertex_numbers[f].v[1] = temp_verts[v+1].v - i;
			v11g[g].vertex_numbers[f].v[2] = temp_verts[v+2].v - i;
		}
	}

	/*
	 * Release scratchpad
	 */
	BrScratchFree(temp_verts);
#if defined(PRUSA_CARMA) && CARMA_GROUP_VERTICES
	compareChunks = NULL;
#endif
#ifdef CARMA_PREP_STATS
	/* a line per prepared model (a measuring aid for the compact formats: DETAILS.md) */
	{
		extern int printf(const char *, ...);
		int zv = 1, zf = 1, maxv = 0, maxf = 0, ff = 0;
		float u0 = 1e30f, u1 = -1e30f, w0 = 1e30f, w1 = -1e30f;
		float p0 = 1e30f, p1 = -1e30f;
		for (g = 0; g < ng; g++) {
			for (v = 0; v < v11g[g].nvertices; v++) {
				int k;
				if (v11g[g].vertex_colours[v]) zv = 0;
				if (v11g[g].map[v].v[0] < u0) u0 = v11g[g].map[v].v[0];
				if (v11g[g].map[v].v[0] > u1) u1 = v11g[g].map[v].v[0];
				if (v11g[g].map[v].v[1] < w0) w0 = v11g[g].map[v].v[1];
				if (v11g[g].map[v].v[1] > w1) w1 = v11g[g].map[v].v[1];
				for (k = 0; k < 3; k++) {
					if (v11g[g].position[v].v[k] < p0) p0 = v11g[g].position[v].v[k];
					if (v11g[g].position[v].v[k] > p1) p1 = v11g[g].position[v].v[k];
				}
			}
			for (f = 0; f < v11g[g].nfaces; f++) {
				if (v11g[g].face_colours[f]) zf = 0;
				ff |= v11g[g].face_flags[f];
			}
			if (v11g[g].nvertices > maxv) maxv = v11g[g].nvertices;
			if (v11g[g].nfaces > maxf) maxf = v11g[g].nfaces;
			{
				/* the group's ranges: UVs and positions per axis */
				float lo[5] = {1e30f, 1e30f, 1e30f, 1e30f, 1e30f}, hi[5] = {-1e30f, -1e30f, -1e30f, -1e30f, -1e30f};
				for (v = 0; v < v11g[g].nvertices; v++) {
					float x[5];
					int k;
					x[0] = v11g[g].map[v].v[0];
					x[1] = v11g[g].map[v].v[1];
					x[2] = v11g[g].position[v].v[0];
					x[3] = v11g[g].position[v].v[1];
					x[4] = v11g[g].position[v].v[2];
					for (k = 0; k < 5; k++) {
						if (x[k] < lo[k]) lo[k] = x[k];
						if (x[k] > hi[k]) hi[k] = x[k];
					}
				}
				printf("prepg %d %d %g %g %g %g %g\n", v11g[g].nvertices, v11g[g].nfaces,
					hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], hi[3] - lo[3], hi[4] - lo[4]);
			}
		}
		printf("prep %s nv %d nf %d ng %d maxv %d maxf %d zv %d zf %d upd %d flags %x ff %x u %g %g v %g %g p %g %g\n",
			model->identifier ? model->identifier : "?", nv, nf, ng, maxv, maxf, zv, zf,
			!!(model->flags & BR_MODF_UPDATEABLE), model->flags, ff, u0, u1, w0, w1, p0, p1);
	}
#endif
}

/*
 * Find bounding radius of model
 */
static void PrepareBoundingRadius(br_model *model)
{
	float d,max = 0.0F;
	int v;
	br_vertex *vp;

	for(v=0, vp = model->vertices ; v< model->nvertices; v++, vp++) {
		d = BrScalarToFloat(vp->p.v[0]) * BrScalarToFloat(vp->p.v[0]) +
			BrScalarToFloat(vp->p.v[1]) * BrScalarToFloat(vp->p.v[1]) +
			BrScalarToFloat(vp->p.v[2]) * BrScalarToFloat(vp->p.v[2]);

		if(d>max)
			max = d;
	}

	model->radius = BrFloatToScalar(BrFloatSqrt(max));
}

static br_scalar PrepareCentredBoundingRadius(br_model *model,const br_vector3 * centre)
{
	float d,max = 0.0F;
	int v;
	br_vertex *vp;
	float rp[3];

	for(v=0, vp = model->vertices ; v< model->nvertices; v++, vp++) {

		rp[0]=BrScalarToFloat(vp->p.v[0]) - BrScalarToFloat(centre->v[0]);
		rp[1]=BrScalarToFloat(vp->p.v[1]) - BrScalarToFloat(centre->v[1]);
		rp[2]=BrScalarToFloat(vp->p.v[2]) - BrScalarToFloat(centre->v[2]);

		d = rp[0]*rp[0] + rp[1]*rp[1] + rp[2]*rp[2];

		if(d>max)
			max = d;
	}

	return BrFloatToScalar(BrFloatSqrt(max));
}

/*
 * Find bounding box of model
 */
static void PrepareBoundingBox(br_model *model)
{
	int axis,v;
	br_vertex *vp;
	br_scalar x;

	/*
	 * Initialise bounding box to first vertex
	 */
	for(axis = 0; axis < 3; axis++ )
		model->bounds.min.v[axis] = model->bounds.max.v[axis] =
			model->vertices[0].p.v[axis];

	/*
	 * Expand bounding box with remaining vertices
	 */
	for(v=1, vp = model->vertices+1 ; v< model->nvertices; v++, vp++) {
		for(axis = 0; axis < 3; axis++) {

			x = vp->p.v[axis];

			if(x > model->bounds.max.v[axis])
				model->bounds.max.v[axis] = x;

			if(x < model->bounds.min.v[axis])
				model->bounds.min.v[axis] = x;
		}
	}
}


void RegenerateFaceNormals(struct v11model *v11m)
{
	int g,f;
//	struct v11face *fp;
	br_vector4 * eqn;
	br_vector3_u16 *vertex_numbers;

	for(g=0; g < v11m->ngroups; g++) {
		eqn=v11m->groups[g].eqn;
		vertex_numbers=v11m->groups[g].vertex_numbers;
		for(f=0; f < v11m->groups[g].nfaces; f++, eqn++,vertex_numbers++) {

			BrPlaneEquation(eqn,
					&v11m->groups[g].position[vertex_numbers->v[0]],
					&v11m->groups[g].position[vertex_numbers->v[1]],
					&v11m->groups[g].position[vertex_numbers->v[2]]);
		}
	}
}

void RegenerateVertexNormals(struct v11model *v11m)
{
	int g,v,f;
//	struct v11face *fp;
	br_vector3_u16 *vertex_numbers;
	br_vector4 *eqn;

//	struct fmt_vertex *vp;
	br_vector3 * normal;
	br_vector3 *normals;

	for(g=0; g < v11m->ngroups; g++) {

		/*
		 * Build a scratch workspace for accumulated normals
		 */
		normals = BrScratchAllocate(sizeof(*normals) * v11m->groups[g].nvertices);
		BrMemSet(normals,0,sizeof(*normals) * v11m->groups[g].nvertices);

		/*
		 * Accumulate normals from each face
		 */
//		fp=v11m->groups[g].faces;
		vertex_numbers=v11m->groups[g].vertex_numbers;
		eqn=v11m->groups[g].eqn;

		for(f=0 ; f < v11m->groups[g].nfaces; f++, vertex_numbers++,eqn++) {
			BrVector3Accumulate(normals+vertex_numbers->v[0],(br_vector3 *)eqn);
			BrVector3Accumulate(normals+vertex_numbers->v[1],(br_vector3 *)eqn);
			BrVector3Accumulate(normals+vertex_numbers->v[2],(br_vector3 *)eqn);

		}

		/*
		 * Normalise accumulated normals into vertices
		 */
#ifdef CARMA_PACKED_NORMALS
		for(v=0; v < v11m->groups[g].nvertices; v++) {
			br_vector3 n;
			BrVector3Normalise(&n,normals+v);
			carma_pack_normal(&v11m->groups[g].normal8[v], &n);
		}
		(void)normal;
#else
		normal = v11m->groups[g].normal;
		for(v=0; v < v11m->groups[g].nvertices; v++,normal++)
			BrVector3Normalise(normal,normals+v);
#endif

		BrScratchFree(normals);
	}
}

#ifdef PRUSA_CARMA
/*
 * Zeros shared by the colours of compacted models (BrModelCompactPrepared): const, so a write
 * faults on the PC as it would in the printer's flash
 */
#if CARMA_GROUP_VERTICES
#define CARMA_ZERO_COLOURS (2 * CARMA_GROUP_VERTICES)
#else
#define CARMA_ZERO_COLOURS 1024
#endif
const br_colour carma_zero_colours[CARMA_ZERO_COLOURS];

/* whether an array of n colours or face flags is all zero and the shared zeros can stand for it */
static int carma_all_zero(const void *array, int n, int size)
{
	const char *p = array;
	int i;

	for (i = 0; i < n * size; i++)
		if (p[i])
			return 0;
	return n <= CARMA_ZERO_COLOURS;
}

/*
 * The plane of a face whose group stores none (formats.h carma_group_eqn): BrPlaneEquation() on
 * its vertices, with the square root in single precision (the same result)
 */
br_vector4 *carma_face_plane(const struct v11group *g, int f, br_vector4 *out)
{
	br_vector3 p[3];
	const br_vector3 *v0 = carma_group_pos(g, carma_face_vertex(g, f, 0), &p[0]);
	const br_vector3 *v1 = carma_group_pos(g, carma_face_vertex(g, f, 1), &p[1]);
	const br_vector3 *v2 = carma_group_pos(g, carma_face_vertex(g, f, 2), &p[2]);
	float ax = v1->v[0] - v0->v[0], ay = v1->v[1] - v0->v[1], az = v1->v[2] - v0->v[2];
	float bx = v2->v[0] - v0->v[0], by = v2->v[1] - v0->v[1], bz = v2->v[2] - v0->v[2];
	float nx = ay * bz - az * by;
	float ny = az * bx - ax * bz;
	float nz = ax * by - ay * bx;
	float l = sqrtf(nx * nx + ny * ny + nz * nz);

	if (l != 0) {
		l = 1.0F / l;
		nx *= l;
		ny *= l;
		nz *= l;
	} else {
		nx = 0.0F;
		ny = 0.0F;
		nz = 1.0F;
	}
	out->v[0] = nx;
	out->v[1] = ny;
	out->v[2] = nz;
	out->v[3] = nx * v0->v[0] + ny * v0->v[1] + nz * v0->v[2];
	return out;
}

/*
 * A group on its way into a compacted model (BrModelCompactPrepared)
 */
typedef struct carma_compact {
	const struct v11group *g;
	br_uint_16 flags;	/* CARMA_GROUPF_* it will have */
	br_int_16 map_off[2];	/* formats.h carma_map16 */
	br_int_32 pos_off[3];	/* formats.h carma_pos16 */
	int nvertices;		/* the distinct ones */
	br_uint_16 *order;	/* the vertices it keeps, in their new order */
	br_uint_16 *number;	/* each old vertex's new number */
} carma_compact;

static br_int_32 carma_round(br_scalar x)
{
	return (br_int_32)(x >= BR_SCALAR(0.0) ? x + BR_SCALAR(0.5) : x - BR_SCALAR(0.5));
}

/*
 * Whether a group's UVs fit the 16-bit form (formats.h carma_map16): whole repeats off, the rest
 * under 128 repeats at 1/512 a step; 93 % of the track's vertices do (DETAILS.md, Prepared
 * models), the others keep their floats
 */
static int carma_map16_fits(const struct v11group *g, br_int_16 off[2])
{
	br_scalar lo[2] = {BR_SCALAR(1e30), BR_SCALAR(1e30)}, hi[2] = {BR_SCALAR(-1e30), BR_SCALAR(-1e30)};
	int v, k;

	if (g->nvertices == 0)
		return 0;
	for (v = 0; v < g->nvertices; v++) {
		for (k = 0; k < 2; k++) {
			if (g->map[v].v[k] < lo[k])
				lo[k] = g->map[v].v[k];
			if (g->map[v].v[k] > hi[k])
				hi[k] = g->map[v].v[k];
		}
	}
	for (k = 0; k < 2; k++) {
		br_scalar o;
		if (lo[k] < BR_SCALAR(-32768.0) || lo[k] > BR_SCALAR(32767.0))
			return 0;
		o = (br_scalar)(int)lo[k];
		if (o > lo[k])
			o -= BR_SCALAR(1.0);
		if ((hi[k] - o) * CARMA_MAP16_ONE > BR_SCALAR(65535.0))
			return 0;
		off[k] = (br_int_16)o;
	}
	return 1;
}

static void carma_pack_map(const carma_compact *c, int v, br_uint_16 uv[2])
{
	int k;

	for (k = 0; k < 2; k++) {
		br_scalar q = (c->g->map[v].v[k] - c->map_off[k]) * CARMA_MAP16_ONE + BR_SCALAR(0.5);
		uv[k] = q <= BR_SCALAR(0.0) ? 0 : q >= BR_SCALAR(65535.0) ? 65535 : (br_uint_16)q;
	}
}

/*
 * Whether a group's positions fit the 16-bit form (formats.h carma_pos16): on the grid of
 * 1/512 of a unit, under 128 units across on each axis; 99.6 % of the track's vertices do
 * (DETAILS.md, Prepared models), the others keep their floats
 */
static int carma_pos16_fits(const struct v11group *g, br_int_32 off[3])
{
	br_scalar lo[3], hi[3];
	int v, k;

	if (g->nvertices == 0)
		return 0;
	for (k = 0; k < 3; k++) {
		lo[k] = BR_SCALAR(1e30);
		hi[k] = BR_SCALAR(-1e30);
	}
	for (v = 0; v < g->nvertices; v++) {
		for (k = 0; k < 3; k++) {
			if (g->position[v].v[k] < lo[k])
				lo[k] = g->position[v].v[k];
			if (g->position[v].v[k] > hi[k])
				hi[k] = g->position[v].v[k];
		}
	}
	for (k = 0; k < 3; k++) {
		if (lo[k] < BR_SCALAR(-1e6) || hi[k] > BR_SCALAR(1e6))
			return 0;
		off[k] = carma_round(lo[k] * CARMA_POS16_ONE);
		if (carma_round(hi[k] * CARMA_POS16_ONE) - off[k] > 65535)
			return 0;
	}
	return 1;
}

static void carma_pack_pos(const carma_compact *c, int v, br_uint_16 p[3])
{
	int k;

	for (k = 0; k < 3; k++)
		p[k] = (br_uint_16)(carma_round(c->g->position[v].v[k] * CARMA_POS16_ONE) - c->pos_off[k]);
}

/*
 * The order of a group's vertices in what the compacted group keeps of them (0: one will do for
 * both). By position first, as PrepareGroups() sorted them: collision takes the direction of an
 * edge from its two vertex numbers, so that one of the two faces along it has it (Dethrace's
 * finteray.c ModelPickBox, face_list->flags)
 */
#define CARMA_ORDER(x, y) do { if ((x) != (y)) return (x) < (y) ? -1 : 1; } while (0)
static int carma_compare_vertices(const carma_compact *c, int a, int b)
{
	const struct v11group *g = c->g;
	br_uint_16 pa[3], pb[3];
	int k;

	if (c->flags & CARMA_GROUPF_POS16) {
		carma_pack_pos(c, a, pa);
		carma_pack_pos(c, b, pb);
		for (k = 0; k < 3; k++)
			CARMA_ORDER(pa[k], pb[k]);
	} else {
		for (k = 0; k < 3; k++)
			CARMA_ORDER(g->position[a].v[k], g->position[b].v[k]);
	}
	if (c->flags & CARMA_GROUPF_MAP16) {
		carma_pack_map(c, a, pa);
		carma_pack_map(c, b, pb);
		for (k = 0; k < 2; k++)
			CARMA_ORDER(pa[k], pb[k]);
	} else if (!(c->flags & CARMA_GROUPF_NO_MAP)) {
		for (k = 0; k < 2; k++)
			CARMA_ORDER(g->map[a].v[k], g->map[b].v[k]);
	}
	if (!(c->flags & CARMA_GROUPF_NO_NORMALS)) {
		for (k = 0; k < 3; k++)
#ifdef CARMA_PACKED_NORMALS
			CARMA_ORDER(g->normal8[a].v[k], g->normal8[b].v[k]);
#else
			CARMA_ORDER(g->normal[a].v[k], g->normal[b].v[k]);
#endif
	}
	CARMA_ORDER(g->vertex_colours[a], g->vertex_colours[b]);
	return 0;
}

/*
 * What the compacted form of group g is: formats, and which vertices are left (order and number
 * have room for all of them)
 */
static void carma_compact_plan(carma_compact *c, const struct v11group *g, br_uint_16 *order, br_uint_16 *number)
{
	int v, i;

	c->g = g;
	c->flags = g->carma_flags & (CARMA_GROUPF_NO_NORMALS | CARMA_GROUPF_NO_MAP);
	if (carma_pos16_fits(g, c->pos_off))
		c->flags |= CARMA_GROUPF_POS16 | (CARMA_COMPACT_EQN ? 0 : CARMA_GROUPF_NO_EQN);
	if (!(c->flags & CARMA_GROUPF_NO_MAP) && carma_map16_fits(g, c->map_off))
		c->flags |= CARMA_GROUPF_MAP16;
	c->order = order;
	c->number = number;

	/* nearly in order already */
	for (v = 0; v < g->nvertices; v++) {
		for (i = v; i > 0 && carma_compare_vertices(c, order[i - 1], v) > 0; i--)
			order[i] = order[i - 1];
		order[i] = (br_uint_16)v;
	}
	c->nvertices = 0;
	for (i = 0; i < g->nvertices; i++) {
		v = order[i];
		if (i == 0 || carma_compare_vertices(c, order[c->nvertices - 1], v) != 0)
			order[c->nvertices++] = (br_uint_16)v;
		number[v] = (br_uint_16)(c->nvertices - 1);
	}
	if (CARMA_COMPACT_FACE8 && c->nvertices <= 256)
		c->flags |= CARMA_GROUPF_FACE8;
}

/*
 * The arrays of compacted group g one behind the other from address at on, by its flags and
 * counts, each aligned as its type needs; returns the end, aligned as the first. Colours and face
 * flags that are all zero are not kept (carma_zero_colours); edges and user words never are:
 * edges are only for drawing faces as lines, which the game does with a model of its own
 * (PrepareGroups)
 */
static br_uintptr_t carma_compact_lay(struct v11group *g, br_uintptr_t at, int zero_face_colours,
	int zero_vertex_colours, int zero_face_flags)
{
	br_uintptr_t nf = g->nfaces, nv = g->nvertices;

#define CARMA_LAY(field, align, bytes) \
	(at = (at + (align) - 1) & ~(br_uintptr_t)((align) - 1), g->field = (void *)at, at += (bytes))
	g->eqn = NULL;
	if (!(g->carma_flags & CARMA_GROUPF_NO_EQN))
		CARMA_LAY(eqn, 4, nf * sizeof(*g->eqn));
	g->face_colours = g->vertex_colours = (br_colour *)carma_zero_colours;
	if (!zero_face_colours)
		CARMA_LAY(face_colours, 4, nf * sizeof(*g->face_colours));
	if (!zero_vertex_colours)
		CARMA_LAY(vertex_colours, 4, nv * sizeof(*g->vertex_colours));
	CARMA_LAY(position, 4, g->carma_flags & CARMA_GROUPF_POS16 ?
		sizeof(carma_pos16) + nv * sizeof(((carma_pos16 *)0)->p[0]) : nv * sizeof(*g->position));
	g->map = NULL;
	if (g->carma_flags & CARMA_GROUPF_MAP16)
		CARMA_LAY(map, 2, sizeof(carma_map16) + nv * sizeof(((carma_map16 *)0)->uv[0]));
	else if (!(g->carma_flags & CARMA_GROUPF_NO_MAP))
		CARMA_LAY(map, 4, nv * sizeof(*g->map));
	g->normal = NULL;
#ifdef CARMA_PACKED_NORMALS
	g->normal8 = NULL;
	if (!(g->carma_flags & CARMA_GROUPF_NO_NORMALS))
		CARMA_LAY(normal8, 1, nv * sizeof(*g->normal8));
#else
	if (!(g->carma_flags & CARMA_GROUPF_NO_NORMALS))
		CARMA_LAY(normal, 4, nv * sizeof(*g->normal));
#endif
	if (g->carma_flags & CARMA_GROUPF_FACE8)
		CARMA_LAY(vertex_numbers, 1, nf * 3);
	else
		CARMA_LAY(vertex_numbers, 2, nf * sizeof(*g->vertex_numbers));
	g->face_flags = (br_uint_8 *)carma_zero_colours;
	if (!zero_face_flags)
		CARMA_LAY(face_flags, 1, nf * sizeof(*g->face_flags));
	g->edges = NULL;
	g->nedges = 0;
	g->face_user = NULL;
	g->vertex_user = NULL;
#undef CARMA_LAY
	return PREP_ALIGN(at);
}

/*
 * A prepared model whose original faces and vertices are gone (Dethrace's DodgyModelUpdate does
 * that to the track's models once it has looked up each group's material) is only ever read
 * again: no partial update can reach it, so its user words (prepared vertex and face -> original
 * one) are dead, and nothing writes the colours of a track model. Moved into a block of its own,
 * group by group, without the user words and edges and with colours and face flags that are all
 * zero pointing at shared zeros; vertex numbers in bytes, positions and UVs in 16 bits where they fit, no plane equations then (formats.h
 * CARMA_GROUPF_*; CARMA_COMPACT_EQN 1 keeps them), no normals or UVs in the groups the game
 * marked, and one vertex for all that are the same after that. A model that still has its
 * originals is left alone.
 */
#define CARMA_ZERO_ARRAYS(g) \
	carma_all_zero((g).face_colours, (g).nfaces, sizeof(*(g).face_colours)), \
	carma_all_zero((g).vertex_colours, (g).nvertices, sizeof(*(g).vertex_colours)), \
	carma_all_zero((g).face_flags, (g).nfaces, sizeof(*(g).face_flags))
void BR_PUBLIC_ENTRY BrModelCompactPrepared(br_model *model)
{
	struct v11model *om, *nm;
	const struct v11group *og;
	carma_compact *plan;
	br_uint_16 *words;
	br_uintptr_t at;
	br_size_t record;
	int g, i, k, nv, ngroups, grid;

	om = model->prepared;
	if (om == NULL || om->ngroups == 0 || om->groups == NULL || model->faces != NULL || model->vertices != NULL)
		return;

	og = om->groups;
	ngroups = om->ngroups;
	nv = 0;
	for (g = 0; g < ngroups; g++) {
		if (og[g].carma_flags & (CARMA_GROUPF_POS16 | CARMA_GROUPF_MAP16))
			return; /* compacted before */
		nv += og[g].nvertices;
	}

	/*
	 * Each group's form, then the size of the whole
	 */
	plan = BrScratchAllocate(ngroups * sizeof(*plan) + 2 * nv * sizeof(*words));
	words = (br_uint_16 *)(plan + ngroups);
	record = CARMA_COMPACT_RECORD ? CARMA_SHORT_GROUP : sizeof(*og);
	grid = 0;
	for (g = 0; g < ngroups; g++) {
		int zeros[3] = {CARMA_ZERO_ARRAYS(og[g])};

		carma_compact_plan(&plan[g], &og[g], words, words + og[g].nvertices);
		words += 2 * og[g].nvertices;
		if (!(zeros[0] && zeros[1] && zeros[2] && (plan[g].flags & CARMA_GROUPF_NO_EQN) &&
			(plan[g].flags & CARMA_GROUPF_NO_NORMALS)))
			record = sizeof(*og);
	}
	at = sizeof(*nm) + ngroups * record;
	for (g = 0; g < ngroups; g++) {
		struct v11group sizes = og[g];

		sizes.nvertices = (br_uint_16)plan[g].nvertices;
		sizes.carma_flags = plan[g].flags;
		at = carma_compact_lay(&sizes, at, CARMA_ZERO_ARRAYS(og[g]));
		grid |= plan[g].flags & CARMA_GROUPF_POS16;
	}

	nm = BrResAllocate(model, at, BR_MEMORY_PREPARED_MODEL);
	*nm = *om;
	nm->size = at;
	nm->groups = record == sizeof(*og) ? (struct v11group *)(nm + 1) : NULL;
	at = (br_uintptr_t)(nm + 1) + ngroups * record;

	for (g = 0; g < ngroups; g++) {
		struct v11group whole, *ng = &whole;
		const carma_compact *c = &plan[g];

		*ng = og[g];
		ng->nvertices = (br_uint_16)c->nvertices;
		ng->carma_flags = c->flags;
		at = carma_compact_lay(ng, at, CARMA_ZERO_ARRAYS(og[g]));

		for (i = 0; i < og[g].nfaces; i++) {
			for (k = 0; k < 3; k++) {
				br_uint_16 n = c->number[og[g].vertex_numbers[i].v[k]];

				if (c->flags & CARMA_GROUPF_FACE8)
					((br_uint_8 (*)[3])ng->vertex_numbers)[i][k] = (br_uint_8)n;
				else
					ng->vertex_numbers[i].v[k] = n;
			}
		}
		if (ng->eqn != NULL)
			BrMemCpy(ng->eqn, og[g].eqn, og[g].nfaces * sizeof(*ng->eqn));
		if (ng->face_colours != carma_zero_colours)
			BrMemCpy(ng->face_colours, og[g].face_colours, og[g].nfaces * sizeof(*ng->face_colours));
		if (ng->face_flags != (const br_uint_8 *)carma_zero_colours)
			BrMemCpy(ng->face_flags, og[g].face_flags, og[g].nfaces * sizeof(*ng->face_flags));

		if (c->flags & CARMA_GROUPF_POS16)
			for (k = 0; k < 3; k++)
				((carma_pos16 *)ng->position)->off[k] = c->pos_off[k];
		if (c->flags & CARMA_GROUPF_MAP16)
			for (k = 0; k < 2; k++)
				((carma_map16 *)ng->map)->off[k] = c->map_off[k];
		for (i = 0; i < c->nvertices; i++) {
			int v = c->order[i];

			if (c->flags & CARMA_GROUPF_POS16)
				carma_pack_pos(c, v, ((carma_pos16 *)ng->position)->p[i]);
			else
				ng->position[i] = og[g].position[v];
			if (c->flags & CARMA_GROUPF_MAP16)
				carma_pack_map(c, v, ((carma_map16 *)ng->map)->uv[i]);
			else if (ng->map != NULL)
				ng->map[i] = og[g].map[v];
#ifdef CARMA_PACKED_NORMALS
			if (ng->normal8 != NULL)
				ng->normal8[i] = og[g].normal8[v];
#else
			if (ng->normal != NULL)
				ng->normal[i] = og[g].normal[v];
#endif
			if (ng->vertex_colours != carma_zero_colours)
				ng->vertex_colours[i] = og[g].vertex_colours[v];
		}
		BrMemCpy((char *)(nm + 1) + g * record, ng, record);
	}

	/*
	 * Positions on the grid move by up to half a step: the bounds (on-screen tests: a model fully
	 * inside is drawn without clipping) grow by two steps
	 */
	if (grid) {
		const br_scalar grow = BR_SCALAR(2.0) / CARMA_POS16_ONE;

		for (k = 0; k < 3; k++) {
			model->bounds.min.v[k] -= grow;
			model->bounds.max.v[k] += grow;
			nm->bounds.min.v[k] -= grow;
			nm->bounds.max.v[k] += grow;
		}
		model->radius += BR_SCALAR(2.0) * grow;
		nm->radius += BR_SCALAR(2.0) * grow;
		nm->centred_radius += BR_SCALAR(2.0) * grow;
	}

	BrScratchFree(plan);
	model->prepared = nm;
	BrResFree(om);
}
#endif

/*
 * Do all model preprocessing
 */
void BR_PUBLIC_ENTRY BrModelUpdate(br_model *model, br_uint_16 flags)
{
	int g,f,v;
	struct v11model *v11m;
//	struct fmt_vertex *fvp;
	br_vector3 * position;
	br_vector2 * map;
	br_vector3 * normal;
	br_vector4 * eqn;
	br_face * fp;
	br_vertex * vp;

	br_vector3 centre;
	br_scalar centred_radius;
	br_bounds3 old_bounds;
	br_boolean centre_valid=BR_FALSE;

	/*
	 * Do not do anything if model is marked as being pre-prepared
	 */
	if(model->flags & BR_MODF_PREPREPARED)
		return;

	/*
	 * Choke if model has no faces or vertices
	 */
	if(model->faces == NULL || model->vertices == NULL)
			BR_FAILURE1("BrModelUpdate: model has no faces or vertices (%s)",
				model->identifier?model->identifier:"<NULL>");

	v11m = model->prepared;
	if(v11m){
		// initialise the centre and radius to the old centre and radius
		centre=v11m->centre;
        centred_radius=v11m->centred_radius;
		centre_valid=BR_TRUE; // assume the old radius is either correct or will be overwritten with a correct value
	}


	/*
	 * Re-copy the vertices if the pivot has moved
	 */
	if(flags & BR_MODU_PIVOT)
		flags |= BR_MODU_VERTEX_POSITIONS;

	/*
 	 * Backwards compatibility
	 */
	if(model->flags & (BR_MODF_GENERATE_TAGS | BR_MODF_KEEP_ORIGINAL)) {
		model->flags |= BR_MODF_UPDATEABLE;
	}

	/*
	 * Bounds
	 *
	 */
	if(!(model->flags & BR_MODF_CUSTOM_BOUNDS) && (flags & (BR_MODU_VERTICES|BR_MODU_VERTEX_POSITIONS))) {
		PrepareBoundingRadius(model);
		PrepareBoundingBox(model);
// use the average of the bounds as an approximation to the centre of the model (that gives the minimal bounding radius)
		centre.v[0]=BR_CONST_DIV(model->bounds.min.v[0]+model->bounds.max.v[0],2);
		centre.v[1]=BR_CONST_DIV(model->bounds.min.v[1]+model->bounds.max.v[1],2);
		centre.v[2]=BR_CONST_DIV(model->bounds.min.v[2]+model->bounds.max.v[2],2);
		centred_radius=PrepareCentredBoundingRadius(model,&centre);
		centre_valid=BR_TRUE;
	}else if((model->flags & BR_MODF_CUSTOM_BOUNDS) && (flags & (BR_MODU_VERTICES|BR_MODU_VERTEX_POSITIONS))) {
		old_bounds=model->bounds;
		PrepareBoundingBox(model);
// use the average of the bounds as an approximation to the centre of the model (that gives the minimal bounding radius)
		centre.v[0]=BR_CONST_DIV(model->bounds.min.v[0]+model->bounds.max.v[0],2);
		centre.v[1]=BR_CONST_DIV(model->bounds.min.v[1]+model->bounds.max.v[1],2);
		centre.v[2]=BR_CONST_DIV(model->bounds.min.v[2]+model->bounds.max.v[2],2);
		model->bounds=old_bounds;
		centred_radius=PrepareCentredBoundingRadius(model,&centre);
		centre_valid=BR_TRUE;
	}

	/*
	 * Catch internal update - just look up new material stored pointers
	 */
	if (flags & _BR_MODU_RESERVED &&
		!(model->flags & BR_MODF_USED_PREPARED_USER)) {

		v11m = model->prepared;

		for(g=0; g < v11m->ngroups; g++) {

			ASSERT(v11m->groups[g].face_user[0] < model->nfaces);

			fp = model->faces + v11m->groups[g].face_user[0];

			v11m->groups[g].stored = fp->material != NULL? fp->material->stored: NULL;
		}

	/*
	 * See if the only thing needed is to copy new parts over
	 */
	} else if (model->prepared &&
		!(flags & ~(MODU_VERTEX_COPY_FLAGS | MODU_FACE_COPY_FLAGS)) &&
		!(model->flags & BR_MODF_USED_PREPARED_USER)) {

		v11m = model->prepared;

		/*
		 * Transcribe any vertex info
		 */
		if(model->vertices && (flags & MODU_VERTEX_COPY_FLAGS)) {
			for(g=0; g < v11m->ngroups; g++) {
				for(v=0; v < v11m->groups[g].nvertices; v++) {
//					fvp = v11m->groups[g].vertices+v;
					position=v11m->groups[g].position+v;
					normal=v11m->groups[g].normal+v;
					map=v11m->groups[g].map+v;

					ASSERT(v11m->groups[g].vertex_user[v] < model->nvertices);
					vp = model->vertices + v11m->groups[g].vertex_user[v];

					if(flags & BR_MODU_VERTEX_POSITIONS) {
						position->v[0] = vp->p.v[0] - model->pivot.v[0];
						position->v[1] = vp->p.v[1] - model->pivot.v[1];
						position->v[2] = vp->p.v[2] - model->pivot.v[2];
					}

					if(flags & BR_MODU_VERTEX_COLOURS)
                        v11m->groups[g].vertex_colours[v] =
						    BR_COLOUR_RGBA(vp->red, vp->grn, vp->blu, vp->index);

					if(flags & BR_MODU_VERTEX_MAPPING)
						*map = vp->map;

					if((flags & BR_MODU_VERTEX_NORMALS) && (model->flags & BR_MODF_CUSTOM_NORMALS)) {
#ifdef CARMA_PACKED_NORMALS
						br_vector3 n;
						n.v[0] = BrFractionToScalar(vp->n.v[0]);
						n.v[1] = BrFractionToScalar(vp->n.v[1]);
						n.v[2] = BrFractionToScalar(vp->n.v[2]);
						carma_pack_normal(&v11m->groups[g].normal8[v], &n);
						(void)normal;
#else
						normal->v[0] = BrFractionToScalar(vp->n.v[0]);
						normal->v[1] = BrFractionToScalar(vp->n.v[1]);
						normal->v[2] = BrFractionToScalar(vp->n.v[2]);
#endif
                    }
				}
			}
		}

		/*
		 * Transcribe any face info
		 */
		if(model->faces && (flags & MODU_FACE_COPY_FLAGS)) {

			for(g=0; g < v11m->ngroups; g++) {
				for(f=0; f < v11m->groups[g].nfaces; f++) {
					eqn=v11m->groups[g].eqn+v;

					ASSERT(v11m->groups[g].face_user[f] < model->nfaces);
					fp = model->faces+v11m->groups[g].face_user[f];

					if(flags & BR_MODU_FACE_COLOURS)
				        v11m->groups[g].face_colours[f] = BR_COLOUR_RGBA(fp->red, fp->grn, fp->blu, fp->index);

					if((flags & BR_MODU_FACE_EQUATIONS) && (model->flags & BR_MODF_CUSTOM_EQUATIONS)) {
						eqn->v[0] = BrFractionToScalar(fp->n.v[0]);
						eqn->v[1] = BrFractionToScalar(fp->n.v[1]);
						eqn->v[2] = BrFractionToScalar(fp->n.v[2]);
						eqn->v[3] = fp->d;
                    }
				}
			}
		}

		if(flags & BR_MODU_VERTEX_POSITIONS) {

			if(!(model->flags & BR_MODF_CUSTOM_NORMALS))
				RegenerateVertexNormals(v11m);

			if(!(model->flags & BR_MODF_CUSTOM_EQUATIONS))
				RegenerateFaceNormals(v11m);
		}

		v11m->bounds = model->bounds;
		v11m->radius = model->radius;
		if(centre_valid && centred_radius<model->radius){
			v11m->centre=centre;
			v11m->centred_radius=centred_radius;
		}else{
			v11m->centre.v[0]=0;
			v11m->centre.v[1]=0;
			v11m->centre.v[2]=0;
			v11m->centred_radius=model->radius;
		}
	} else {
		/*
		 *	Regenerate from scratch...
		 */

		/*
		 * If model has no faces or vertices, do nothing
		 */
		if(model->faces == NULL || model->vertices == NULL)
			return;

		/*
		 * Generate all face normals
		 */
		if (!(model->flags & BR_MODF_CUSTOM_EQUATIONS))
			PrepareFaceNormals(model);

		/*
		 * Check that faces do not reference non-existant vertices and set
		 * flag to say of model uses default material
		 */
		fp = model->faces;
		model->flags &= ~MODF_USES_DEFAULT;

		for(f=0; f< model->nfaces; f++, fp++) {

			if(fp->material == NULL)
				model->flags |= MODF_USES_DEFAULT;

			for(v=0; v < 3; v++)
				if(fp->vertices[v] >= model->nvertices)
					BR_ERROR2("face references invalid vertex f=%d v=%d",f,v);
		}

		PrepareGroups(model);
		BrPrepareEdges(model);

		v11m = model->prepared;

		v11m->bounds = model->bounds;
		v11m->radius = model->radius;
		if(centre_valid && centred_radius<model->radius){
			v11m->centre=centre;
			v11m->centred_radius=centred_radius;
		}else{
			v11m->centre.v[0]=0;
			v11m->centre.v[1]=0;
			v11m->centre.v[2]=0;
			v11m->centred_radius=model->radius;
		}
	}

	/*
	 * Release original faces and vertices if model is not updateable
	 */
	if(!(model->flags & BR_MODF_UPDATEABLE)) {
		if(model->faces)
			BrResFree(model->faces);

		if(model->vertices)
			BrResFree(model->vertices);

		model->faces = NULL;
		model->vertices = NULL;

		model->nfaces = 0;
		model->nvertices = 0;
	}

	/*
	 * Generate stored object, if renderer is available
	 */

    // JeffH Removed conditional ...

	// if(v1db.renderer && v1db.format_model &&
	// 	!(model->flags & BR_MODF_UPDATEABLE) &&
	// 	(model->flags & BR_MODF_FACES_ONLY)) {
	if (1) {

		br_error r;
		struct br_geometry_stored *sg;
		br_boolean b;
		br_token_value tv[] = {
			{BRT_CAN_SHARE_B, { BR_TRUE}},
			{0},
		};

		/*
		 * Release any existing stored object
		 */
		if(model->stored) {
			ObjectFree(model->stored);
			model->stored = NULL;
		}

		/*
		 * Try and generate a stored version of the model (as faces)
		 */
		r = GeometryV1ModelStoredNew(v1db.format_model, v1db.renderer, &sg, model->prepared, BRT_TRIANGLE, tv);

		if((r == BRE_OK) && (sg != NULL)) {
			/*
			 * It worked, remember the pointer
			 */
			model->stored = sg;

			/*
			 * If the resulting buffer does not share any of the prepared data, ditch it
			 */
			r = ObjectQuery(sg,&b,BRT_SHARED_B);

			if(r==BRE_OK && b == BR_FALSE) {
				BrResFree(model->prepared);
				model->prepared = NULL;
			}
		}
	}
}

/*
 * Clear up a prepared model
 */
void BrModelClear(struct br_model *model)
{
	if(model->stored) {
		ObjectFree(model->stored);
		model->stored = NULL;
	}
}

void BrModelClearPrepared(struct br_model *model)
{
	if(model->prepared) {
		BrResFree(model->prepared);
		model->prepared = NULL;
	}
}
