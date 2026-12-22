#include "skidmark.h"
#ifdef PRUSA_CARMA
#include "carma_tune.h"
#endif
#include "brender.h"
#include "globvars.h"
#include "globvrbm.h"
#include "harness/trace.h"
#include "loading.h"
#include "oil.h"
#include "piping.h"
#include "utility.h"
#ifdef PRUSA_CARMA
#include "formats.h" /* struct v11model */
#include "finteray.h" /* FindFace */
#endif
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

// GLOBAL: CARM95 0x00530190
#ifdef PRUSA_CARMA
tSkid gSkids[CARMA_SKIDS]; /* port/carma_tune.h */
static tU16 gNext_skid;    /* the oldest mark, the next one's slot */
#else
tSkid gSkids[100];
#endif

// GLOBAL: CARM95 0x00507030
char* gBoring_material_names[2] = { "OILSMEAR.MAT", "ROBSMEAR.MAT" };

// GLOBAL: CARM95 0x00507038
char* gMaterial_names[2] = { "OILSMEAR.MAT", "GIBSMEAR.MAT" };

// IDA: void __usercall AdjustSkid(int pSkid_num@<EAX>, br_matrix34 *pMatrix@<EDX>, int pMaterial_index@<EBX>)
// FUNCTION: CARM95 0x00401000
void AdjustSkid(int pSkid_num, br_matrix34* pMatrix, int pMaterial_index) {
    memcpy(&gSkids[pSkid_num].actor->t.t.mat, pMatrix, sizeof(br_matrix34));
    memcpy(&gSkids[pSkid_num].pos, &pMatrix->m[3][0], sizeof(br_vector3));
    gSkids[pSkid_num].actor->material = MaterialFromIndex(pMaterial_index);
    gSkids[pSkid_num].actor->render_style = BR_RSTYLE_DEFAULT;
}

// IDA: br_material* __usercall MaterialFromIndex@<EAX>(int pIndex@<EAX>)
// FUNCTION: CARM95 0x00401088
br_material* MaterialFromIndex(int pIndex) {
    if (pIndex <= -2) {
        return gMaterial[-2 - pIndex];
    } else {
        return gCurrent_race.material_modifiers[pIndex].skid_mark_material;
    }
}

#ifdef PRUSA_CARMA
/* Blood on the road: the wheels' trails and the splats */
static br_material* gSplat_material;
#define IS_BLOOD(MATERIAL) ((MATERIAL) == gMaterial[1] || (MATERIAL) == gSplat_material)

/* The model all marks share (port/carma_tune.h CARMA_SKIDS): the mark's texture coordinates go
 * into its prepared vertices, then it is drawn at once (z buffer, no order tables). */
static void BR_CALLBACK DrawSkid(br_actor* actor, br_model* model, br_material* material, void* render_data, br_uint_8 style, int on_screen) {
    const tSkid* mark = actor->type_data;
    struct v11group* group = V11MODEL(model)->groups;
    int i;

    for (i = 0; i < group->nvertices; i++) {
        group->map[i].v[0] = group->position[i].v[0] < 0.0f ? mark->map_from : mark->map_to;
    }
    BrZbModelRender(actor, model, material, style, on_screen, 0);
}

#if CARMA_BLOOD
/* The splats' texture: a blot with drops around it, in the trails' colours */
static void InitSplat(void) {
    enum { SIZE = 32 };
    static const signed char drops[][3] = { { 13, 3, 3 }, { -11, 9, 4 }, { 4, -13, 3 }, { -6, -12, 2 }, { 9, 11, 2 }, { -14, -3, 2 }, { 2, 14, 2 }, { 12, -8, 1 } };
    br_pixelmap* pix;
    int x, y, i;

    gSplat_material = BrMaterialAllocate("GIBSPLAT.MAT");
    pix = BrPixelmapAllocate(BR_PMT_INDEX_8, SIZE, SIZE, NULL, BR_PMAF_NORMAL);
    pix->identifier = BrResStrDup(pix, "GIBSPLAT.PIX");
    for (y = 0; y < SIZE; y++) {
        for (x = 0; x < SIZE; x++) {
            const float dx = x - 15.5f, dy = y - 15.5f, r2 = dx * dx + dy * dy;
            const float a = atan2f(dy, dx);
            const float edge = 9.0f + 1.6f * sinf(3.0f * a + 0.7f) + 1.3f * sinf(5.0f * a + 2.1f) + 0.9f * sinf(8.0f * a);
            br_uint_8 c = r2 < (edge - 1.5f) * (edge - 1.5f) ? 2 : r2 < edge * edge ? 9 : 0;
            for (i = 0; c == 0 && i < COUNT_OF(drops); i++) {
                const float ex = dx - drops[i][0], ey = dy - drops[i][1];
                if (ex * ex + ey * ey < drops[i][2] * (drops[i][2] + 0.5f) * 0.6f) {
                    c = 2;
                }
            }
            ((br_uint_8*)pix->pixels)[y * pix->row_bytes + x] = c;
        }
    }
    BrMapAdd(pix);
    gSplat_material->flags = gMaterial[1]->flags;
    gSplat_material->ka = gMaterial[1]->ka;
    gSplat_material->kd = gMaterial[1]->kd;
    gSplat_material->ks = gMaterial[1]->ks;
    gSplat_material->power = gMaterial[1]->power;
    gSplat_material->index_base = gMaterial[1]->index_base;
    gSplat_material->index_range = gMaterial[1]->index_range;
    gSplat_material->index_shade = gMaterial[1]->index_shade;
    gSplat_material->colour_map = pix;
    BrMatrix23Identity(&gSplat_material->map_transform);
    BrMaterialAdd(gSplat_material);
}

/* One splat, `size` across, in the plane through `pos`; it takes the oldest mark's slot */
static void LaySplat(const br_vector3* pos, const br_vector3* normal, br_scalar size) {
    tSkid* mark = &gSkids[gNext_skid];
    br_vector3* rows = (br_vector3*)&mark->actor->t.t.mat;
    const br_scalar angle = SRandomBetween(0.0f, 6.28f);
    br_vector3 any;

    gNext_skid = (gNext_skid + 1) % COUNT_OF(gSkids);
    BrVector3Set(&any, cosf(angle), 0.0f, sinf(angle));
    BrVector3Cross(&rows[2], &any, normal);
    BrVector3Normalise(&rows[2], &rows[2]);
    BrVector3Cross(&rows[0], normal, &rows[2]);
    BrVector3Scale(&rows[0], &rows[0], size);
    BrVector3Scale(&rows[2], &rows[2], size);
    BrVector3Set(&rows[1], 0.0f, 0.01f, 0.0f);
    rows[3] = *pos;
    mark->pos = *pos;
    mark->normal = *normal;
    mark->map_from = 0.0f;
    mark->map_to = 1.0f;
    mark->actor->material = gSplat_material;
    mark->actor->render_style = BR_RSTYLE_DEFAULT;
}

void BloodSplat(const br_vector3* pPos, const br_vector3* pCar_v, br_scalar pSize) {
    br_vector3 from, down, floor, normal, drop, along;
    br_scalar t, speed;
    br_material* material;
    int i;

    if (gSplat_material == NULL) {
        return;
    }
    BrVector3Set(&down, 0.0f, -1.0f, 0.0f);
    from = *pPos;
    from.v[1] += 0.1f;
    FindFace(&from, &down, &normal, &t, &material);
    if (t < 0.0f || t > 0.6f || normal.v[1] < 0.5f) {
        return; /* in the air: the ground's turn comes when it lands */
    }
    BrVector3Set(&floor, from.v[0], from.v[1] - t, from.v[2]);
    LaySplat(&floor, &normal, pSize);
    /* two drops thrown the way the car goes, in the same plane */
    along = *pCar_v;
    speed = BrVector3Length(&along);
    if (speed < BR_SCALAR_EPSILON) {
        return;
    }
    BrVector3InvScale(&along, &along, speed);
    for (i = 0; i < 2; i++) {
        const br_scalar far = pSize * SRandomBetween(0.8f + i, 1.3f + i), side = pSize * SRandomBetween(-0.4f, 0.4f);
        BrVector3Set(&drop, along.v[0] * far - along.v[2] * side, 0.0f, along.v[2] * far + along.v[0] * side);
        drop.v[1] = -(drop.v[0] * normal.v[0] + drop.v[2] * normal.v[2]) / normal.v[1];
        BrVector3Accumulate(&drop, &floor);
        LaySplat(&drop, &normal, pSize * SRandomBetween(0.3f, 0.6f));
    }
}
#endif
#endif

// IDA: void __cdecl InitSkids()
// FUNCTION: CARM95 0x004010c8
void InitSkids(void) {
    int skid;
    int mat;
    int sl;
    br_model* square;
    char* str;
#if defined(DETHRACE_FIX_BUGS)
    char mat_name[32];
#endif
#ifdef DETHRACE_3DFX_PATCH
    br_pixelmap* temp;
#endif

    for (mat = 0; mat < COUNT_OF(gMaterial_names); mat++) {
        gMaterial[mat] = BrMaterialFind(gProgram_state.sausage_eater_mode ? gBoring_material_names[mat] : gMaterial_names[mat]);

        if (gMaterial[mat] == NULL) {

#if defined(DETHRACE_FIX_BUGS)
            // Avoid modification of read-only data by strtok.
            strcpy(mat_name, gProgram_state.sausage_eater_mode ? gBoring_material_names[mat] : gMaterial_names[mat]);
            str = strtok(mat_name, ".");
#else
            str = strtok(gProgram_state.sausage_eater_mode ? gBoring_material_names[mat] : gMaterial_names[mat], ".");
#endif

            sl = strlen(str);
            strcat(str, ".PIX");
#ifdef DETHRACE_3DFX_PATCH
            temp = LoadPixelmap(str);
            if (temp != NULL) {
                temp = PurifiedPixelmap(temp);
                BrMapAdd(temp);
            }
#else
            BrMapAdd(LoadPixelmap(str));
#endif
            str[sl] = '\0';
            strcat(str, ".MAT");
            gMaterial[mat] = LoadMaterial(str);
            if (gMaterial[mat] == NULL) {
                BrFatal("C:\\Msdev\\Projects\\DethRace\\SKIDMARK.C", 207, "Couldn't find %s", gMaterial_names[mat]);
            }
#ifdef DETHRACE_3DFX_PATCH
            GlorifyMaterial(&gMaterial[mat], 1);
#endif
            BrMaterialAdd(gMaterial[mat]);

        }
#ifdef DETHRACE_3DFX_PATCH
        else {

            BrMapRemove(gMaterial[mat]->colour_map);
            gMaterial[mat]->colour_map = PurifiedPixelmap(gMaterial[mat]->colour_map);
            BrMapAdd(gMaterial[mat]->colour_map);
            GlorifyMaterial(&gMaterial[mat], 1);
            BrMaterialUpdate(gMaterial[mat], BR_MATU_ALL);
        }
#endif
    }

#if defined(PRUSA_CARMA) && CARMA_BLOOD
    if (!gProgram_state.sausage_eater_mode && gSplat_material == NULL) {
        InitSplat();
    }
#endif
    for (skid = 0; skid < COUNT_OF(gSkids); skid++) {
        gSkids[skid].actor = BrActorAllocate(BR_ACTOR_MODEL, NULL);
        BrActorAdd(gNon_track_actor, gSkids[skid].actor);
        gSkids[skid].actor->t.t.mat.m[1][1] = 0.01f;
        gSkids[skid].actor->render_style = BR_RSTYLE_NONE;
#ifdef PRUSA_CARMA
        gSkids[skid].actor->type_data = &gSkids[skid];
        if (skid != 0) {
            gSkids[skid].actor->model = gSkids[0].actor->model;
            continue;
        }
#endif
        square = BrModelAllocate(NULL, 4, 2);
        BrVector3Set(&square->vertices[0].p, -0.5f, 1.0f, -0.5f);
        BrVector3Set(&square->vertices[1].p, -0.5f, 1.0f, 0.5f);
        BrVector3Set(&square->vertices[2].p, 0.5f, 1.0f, 0.5f);
        BrVector3Set(&square->vertices[3].p, 0.5f, 1.0f, -0.5f);
        BrVector2Set(&square->vertices[0].map, 0.0f, 0.0f);
        BrVector2Set(&square->vertices[1].map, 0.0f, 1.0f);
        BrVector2Set(&square->vertices[2].map, 1.0f, 1.0f);
        BrVector2Set(&square->vertices[3].map, 1.0f, 0.0f);
        square->faces[0].vertices[0] = 0;
        square->faces[0].vertices[1] = 1;
        square->faces[0].vertices[2] = 2;
        square->faces[0].smoothing = 1;
        square->faces[1].vertices[0] = 0;
        square->faces[1].vertices[1] = 2;
        square->faces[1].vertices[2] = 3;
        square->faces[1].smoothing = 1;
#ifdef PRUSA_CARMA
        square->flags |= BR_MODF_CUSTOM;
        square->custom = DrawSkid;
#else
        square->flags |= BR_MODF_KEEP_ORIGINAL;
#endif
        BrModelAdd(square);
        gSkids[skid].actor->model = square;
    }
}

// IDA: void __usercall HideSkid(int pSkid_num@<EAX>)
// FUNCTION: CARM95 0x0040148d
void HideSkid(int pSkid_num) {

    gSkids[pSkid_num].actor->render_style = BR_RSTYLE_NONE;
}

// IDA: void __cdecl HideSkids()
// FUNCTION: CARM95 0x004014ad
void HideSkids(void) {
    int skid;

    for (skid = 0; skid < COUNT_OF(gSkids); skid++) {
        HideSkid(skid);
    }
}

// IDA: void __usercall SkidMark(tCar_spec *pCar@<EAX>, int pWheel_num@<EDX>)
// FUNCTION: CARM95 0x004014e5
void SkidMark(tCar_spec* pCar, int pWheel_num) {
    br_vector3 pos;
    br_vector3 world_pos;
    br_vector3 disp;
    br_vector3 spesh_to_wheel;
    int material_index;
    br_scalar dist;
    br_scalar dist2;
    int on_ground;
    br_material* material;

    on_ground = pCar->susp_height[pWheel_num >> 1] > pCar->oldd[pWheel_num];
    if (!on_ground) {
        pCar->special_start[pWheel_num].v[0] = FLT_MAX;
    }
    if (pCar->blood_remaining[pWheel_num] != 0 && on_ground) {
        pCar->new_skidding |= 1 << pWheel_num;
        material_index = -3;
    } else if (pCar->oil_remaining[pWheel_num] != 0 && on_ground) {
        pCar->new_skidding |= 1 << pWheel_num;
        material_index = -2;
    } else {
        material_index = pCar->material_index[pWheel_num];
        material = gCurrent_race.material_modifiers[material_index].skid_mark_material;
        if (material == NULL) {
            pCar->old_skidding &= ~(1 << pWheel_num);
            return;
        }
    }

    if (((1 << pWheel_num) & pCar->new_skidding) != 0 || ((1 << pWheel_num) & pCar->old_skidding) != 0) {
        if ((pWheel_num & 1) != 0) {
            pos.v[0] = pCar->bounds[1].max.v[0] - 0.1725f;
        } else {
            pos.v[0] = pCar->bounds[1].min.v[0] + 0.1725f;
        }
        pos.v[1] = pCar->wpos[pWheel_num].v[1] - pCar->oldd[pWheel_num];
        pos.v[2] = pCar->wpos[pWheel_num].v[2];
        BrMatrix34ApplyP(&world_pos, &pos, &pCar->car_master_actor->t.t.mat);
        BrVector3InvScale(&world_pos, &world_pos, WORLD_SCALE);
        if (pCar->special_start[pWheel_num].v[0] != FLT_MAX) {

            BrVector3Sub(&spesh_to_wheel, &world_pos, &pCar->special_start[pWheel_num]);
            dist2 = BrVector3Length(&spesh_to_wheel);
            if (dist2 <= BR_SCALAR_EPSILON || (BrVector3Dot(&pCar->direction, &spesh_to_wheel) / dist2 < 0.70700002f)) {
                return;
            }
            world_pos = pCar->special_start[pWheel_num];
            pCar->special_start[pWheel_num].v[0] = FLT_MAX;
        }
        if (((1 << pWheel_num) & pCar->new_skidding) != 0) {
            if (((1 << pWheel_num) & pCar->old_skidding) != 0) {
                BrVector3Sub(&disp, &world_pos, &pCar->prev_skid_pos[pWheel_num]);
                dist = BrVector3Length(&disp);
                if (dist < 0.05f) {
                    return;
                }
                SkidSection(pCar, pWheel_num, &world_pos, material_index);
                pCar->total_length[pWheel_num] = pCar->total_length[pWheel_num] + dist;
                pCar->oil_remaining[pWheel_num] = pCar->oil_remaining[pWheel_num] - dist;
                if (pCar->oil_remaining[pWheel_num] < 0.0f) {
                    pCar->oil_remaining[pWheel_num] = 0.0f;
                }
                pCar->blood_remaining[pWheel_num] = pCar->blood_remaining[pWheel_num] - dist;
                if (pCar->blood_remaining[pWheel_num] < 0.0f) {
                    pCar->blood_remaining[pWheel_num] = 0.0f;
                }
            } else {
                pCar->old_skidding |= 1 << pWheel_num;
                pCar->total_length[pWheel_num] = 0.0f;
                pCar->old_skid[pWheel_num] = -1;
            }
        } else {
            pCar->old_skidding &= ~(1 << pWheel_num);
        }
        pCar->prev_skid_pos[pWheel_num] = world_pos;
        pCar->prev_nor[pWheel_num] = pCar->nor[pWheel_num];
    }
}

// IDA: void __usercall SkidSection(tCar_spec *pCar@<EAX>, int pWheel_num@<EDX>, br_vector3 *pPos@<EBX>, int pMaterial_index@<ECX>)
// FUNCTION: CARM95 0x00401a22
void SkidSection(tCar_spec* pCar, int pWheel_num, br_vector3* pPos, int pMaterial_index) {
    // GLOBAL: CARM95 0x530c88
#ifdef PRUSA_CARMA
#define skid gNext_skid /* the splats take slots as well */
#else
    static tU16 skid;
#endif
    br_material* material;

    if (BrVector3Dot(&pCar->prev_nor[pWheel_num], &pCar->nor[pWheel_num]) < 0.99699998f
        || BR_ABS(BrVector3Dot(&pCar->nor[pWheel_num], pPos) - BrVector3Dot(&pCar->prev_skid_pos[pWheel_num], &pCar->nor[pWheel_num])) > 0.01f) {
        pCar->old_skidding &= ~(1 << pWheel_num);
        pCar->old_skid[pWheel_num] = -1;
        return;
    }

    material = MaterialFromIndex(pMaterial_index);
    if (pCar->old_skid[pWheel_num] >= COUNT_OF(gSkids)
        || gSkids[pCar->old_skid[pWheel_num]].actor->material != material
        || SkidLen(pCar->old_skid[pWheel_num]) > 0.5f
        || FarFromLine2D(pPos, &pCar->skid_line_start[pWheel_num], &pCar->skid_line_end[pWheel_num])
        || Reflex2D(pPos, &pCar->skid_line_start[pWheel_num], &pCar->prev_skid_pos[pWheel_num])) {

        pCar->skid_line_start[pWheel_num] = pCar->prev_skid_pos[pWheel_num];
        pCar->skid_line_end[pWheel_num] = *pPos;
#if defined(PRUSA_CARMA) && CARMA_SKIDS < 100
        /* with few skid marks (port/carma_tune.h) blood is kept longest: a plain mark takes the
         * oldest slot that does not hold blood if there is one, so the
         * trail behind a pedestrian stays in sight while the car keeps skidding */
        if (material != gMaterial[1]) {
            int k;
            for (k = 0; k < COUNT_OF(gSkids); k++) {
                int s = (skid + k) % COUNT_OF(gSkids);
                if (!IS_BLOOD(gSkids[s].actor->material) || gSkids[s].actor->render_style == BR_RSTYLE_NONE) {
                    skid = s;
                    break;
                }
            }
        }
#endif
        gSkids[skid].actor->render_style = BR_RSTYLE_DEFAULT;
        gSkids[skid].actor->material = material;
        gSkids[skid].normal = pCar->nor[pWheel_num];
        StretchMark(&gSkids[skid], &pCar->prev_skid_pos[pWheel_num], pPos, pCar->total_length[pWheel_num]);
        PipeSingleSkidAdjustment(skid, &gSkids[skid].actor->t.t.mat, pMaterial_index);
        pCar->old_skid[pWheel_num] = skid;
        skid = (skid + 1) % COUNT_OF(gSkids);
    } else {
        StretchMark(&gSkids[pCar->old_skid[pWheel_num]], &pCar->skid_line_start[pWheel_num], pPos, pCar->total_length[pWheel_num]);
        PipeSingleSkidAdjustment(pCar->old_skid[pWheel_num], &gSkids[pCar->old_skid[pWheel_num]].actor->t.t.mat, pMaterial_index);
    }
#ifdef PRUSA_CARMA
#undef skid
#endif
}

// IDA: void __usercall StretchMark(tSkid *pMark@<EAX>, br_vector3 *pFrom@<EDX>, br_vector3 *pTo@<EBX>, br_scalar pTexture_start)
// FUNCTION: CARM95 0x00401e7c
void StretchMark(tSkid* pMark, br_vector3* pFrom, br_vector3* pTo, br_scalar pTexture_start) {
    br_vector3 temp;
    br_vector3* rows;
    br_scalar len;
    br_model* model;

    rows = (br_vector3*)&pMark->actor->t.t.mat;
    BrVector3Sub(&temp, pTo, pFrom);
    len = BrVector3Length(&temp);

    if (len < BR_SCALAR_EPSILON) {
        rows[2].v[0] = pMark->normal.v[2] * temp.v[1] - pMark->normal.v[1] * temp.v[2];
        rows[2].v[1] = pMark->normal.v[0] * temp.v[2] - pMark->normal.v[2] * temp.v[0];
        rows[2].v[2] = pMark->normal.v[1] * temp.v[0] - pMark->normal.v[0] * temp.v[1];
    } else {
        rows[2].v[0] = pMark->normal.v[2] * temp.v[1] - pMark->normal.v[1] * temp.v[2];
        rows[2].v[1] = pMark->normal.v[0] * temp.v[2] - pMark->normal.v[2] * temp.v[0];
        rows[2].v[2] = pMark->normal.v[1] * temp.v[0] - pMark->normal.v[0] * temp.v[1];
        rows[2].v[0] = 0.05f / len * rows[2].v[0];
        rows[2].v[1] = 0.05f / len * rows[2].v[1];
        rows[2].v[2] = 0.05f / len * rows[2].v[2];
        rows->v[0] = len / len * temp.v[0];
        rows->v[1] = len / len * temp.v[1];
        rows->v[2] = len / len * temp.v[2];
        BrVector3Add(&temp, pTo, pFrom);
        BrVector3Scale(&pMark->pos, &temp, 0.5f);
        rows[3] = pMark->pos;
#ifdef PRUSA_CARMA
        (void)model;
        pMark->map_from = pTexture_start / 0.05f;
        pMark->map_to = (pTexture_start + len) / 0.05f;
#else
        model = pMark->actor->model;
        model->vertices[1].map.v[0] = pTexture_start / 0.05f;
        model->vertices[0].map.v[0] = model->vertices[1].map.v[0];
        model->vertices[3].map.v[0] = (pTexture_start + len) / 0.05f;
        model->vertices[2].map.v[0] = model->vertices[3].map.v[0];
        BrModelUpdate(model, BR_MODU_ALL);
#endif
    }
}

// IDA: int __usercall FarFromLine2D@<EAX>(br_vector3 *pPt@<EAX>, br_vector3 *pL1@<EDX>, br_vector3 *pL2@<EBX>)
// FUNCTION: CARM95 0x004020dc
int FarFromLine2D(br_vector3* pPt, br_vector3* pL1, br_vector3* pL2) {
    br_vector2 line;
    br_vector2 to_pt;
    br_scalar line_len;
    br_scalar cross;

    line.v[0] = BR_SUB(pL2->v[0], pL1->v[0]);
    line.v[1] = BR_SUB(pL2->v[2], pL1->v[2]);
    to_pt.v[0] = BR_SUB(pPt->v[0], pL2->v[0]);
    to_pt.v[1] = BR_SUB(pPt->v[2], pL2->v[2]);

    cross = (-line.v[0]) * to_pt.v[1] + to_pt.v[0] * line.v[1];
    line_len = BrVector2Length(&line);
    if (fabs(cross) > line_len * 0.05f) {
        return 1;
    } else {
        return 0;
    }
}

// IDA: int __usercall Reflex2D@<EAX>(br_vector3 *pPt@<EAX>, br_vector3 *pL1@<EDX>, br_vector3 *pL2@<EBX>)
// FUNCTION: CARM95 0x00402179
int Reflex2D(br_vector3* pPt, br_vector3* pL1, br_vector3* pL2) {
    br_vector2 line;
    br_vector2 to_pt;

    line.v[0] = pL2->v[0] - pL1->v[0];
    line.v[1] = pL2->v[2] - pL1->v[2];
    to_pt.v[0] = pPt->v[0] - pL2->v[0];
    to_pt.v[1] = pPt->v[2] - pL2->v[2];
    if (BrVector2Dot(&to_pt, &line) < 0.0f) {
        return 1;
    } else {
        return 0;
    }
}

// IDA: br_scalar __usercall SkidLen@<ST0>(int pSkid@<EAX>)
// FUNCTION: CARM95 0x004021f1
br_scalar SkidLen(int pSkid) {
    return BrVector3Length(&gSkids[pSkid].actor->t.t.look_up.look);
}

// IDA: void __usercall InitCarSkidStuff(tCar_spec *pCar@<EAX>)
// FUNCTION: CARM95 0x00402282
void InitCarSkidStuff(tCar_spec* pCar) {
    int wheel;

    pCar->old_skidding = 0;
    for (wheel = 0; wheel < 4; wheel++) {
        pCar->special_start[wheel].v[0] = FLT_MAX;
        pCar->blood_remaining[wheel] = 0.0f;
        pCar->oil_remaining[wheel] = 0.0f;
    }
}

// IDA: void __cdecl SkidsPerFrame()
// FUNCTION: CARM95 0x004022f1
void SkidsPerFrame(void) {
    int skid;

    for (skid = 0; skid < COUNT_OF(gSkids); skid++) {
        if (gSkids[skid].actor->render_style != BR_RSTYLE_NONE) {
            EnsureGroundDetailVisible(&gSkids[skid].actor->t.t.translate.t, &gSkids[skid].normal, &gSkids[skid].pos);
        }
    }
}

// IDA: void __cdecl RemoveMaterialsFromSkidmarks()
void RemoveMaterialsFromSkidmarks(void) {
    int skid;

    for (skid = 0; skid < COUNT_OF(gSkids); skid++) {
        gSkids[skid].actor->material = NULL;
    }
}
