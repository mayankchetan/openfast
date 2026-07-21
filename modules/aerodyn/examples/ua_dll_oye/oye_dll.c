/* oye_dll.c -- Reference implementation of OpenFAST's built-in UA_Mod=6
 * (Stieg Oye dynamic-stall model: single separation-function lag state) as a
 * standalone UA user-DLL (UA_Mod=9), ported term-for-term from
 * modules/aerodyn/src/UnsteadyAero.f90 (f/ua-dll branch line numbers cited
 * throughout) so the acceptance test can show DLL == built-in within
 * double-precision RK4 integration error.
 *
 * Model summary (all branches p%UAMod == UA_OYE):
 *   - one continuous state, x4 = f'' (separation-function lag);
 *     x1 = x2 = x3 unused (forced zero, UnsteadyAero.f90:2958-2963,2563-2567)
 *   - alphaE = alphaF = alpha_34 (Get_HGM_constants:3032-3033, Get_alphaF:3066-3067)
 *   - deriv:  x4' = (f_st(alpha_34) - x4) / (T_f0 * Tu)   (:2959, T_f0 scaling :2916)
 *   - steady: x4  = f_st(alpha_34)                        (HGM_Steady:2803-2817,2847)
 *   - output: Cl = x4*cl_fa + (1-x4)*cl_fs; Cd,Cm static at alpha_34 (:3828-3841)
 *   - separation tables on Cl (AirfoilInfo.f90:883: UA_f_cn false for Oye)
 *
 * Integration: RK4 with stage inputs linearly interpolated between the two
 * endpoint inputs the ABI provides, identical to hgm_dll.c (equivalent to the
 * built-in's UA_Input_ExtrapInterp with 2 input points -- the driver case).
 * The driver cases pin IntegrationMethod=1 (RK4) to match.
 *
 * Param file: REQUIRED per polar: alphaLower, alphaUpper (rad; the f-zeroing
 * anchors of ComputeUASeparationFunction_zero -- take them from the built-in
 * run's .UA.sum). Optional: T_f0 (default 3.0, AirfoilInfo.f90:901).
 *
 * Plain C11. No dependencies beyond libm and ua_dll_common.h.
 */
#include "ua_dll_common.h"

/* ------------------------------------------------------------------ */
/* Per-element state                                                  */
/* ------------------------------------------------------------------ */
typedef struct {
    double  x4;          /* f'' separation-function lag state */
    double  chord;
    int32_t polar_id;
    int     initialized; /* lazy steady-state init on first touch, mirrors
                            OtherState%FirstPass (no elem inputs at init) */
} Elem;

typedef struct {
    int32_t n_elem;
    double  dt;
    double  d34_frac;  /* UA_DllInitInput.d_34_to_ac, chords */
    Elem   *e;
    ua_polar *polars;
    int32_t n_polars;
} Ctx;

/* ------------------------------------------------------------------ */
/* Oye state derivative -- UA_CalcContStateDeriv, UA_OYE branch        */
/* (UnsteadyAero.f90:2958-2963, with shared setup :2903-2938)          */
/* ------------------------------------------------------------------ */
static double oye_deriv(double x4_in, const ua_polar *pol, double chord, double d34_frac,
                        const UA_DllElemInput *u_raw) {
    ua_fixed_input fi = ua_fix_inputs(u_raw);

    double Tu = ua_get_tu(fi.U, chord);                                   /* Get_HGM_constants:3025 */
    double alpha_34 = ua_get_alpha34(fi.vx, fi.vy, u_raw->omega, d34_frac * chord); /* :3028 */
    /* OYE branch of Get_HGM_constants (:3032-3033): alphaE = alpha_34, no
     * MPi2Pi wrap (that only happens on the ShedEffect path). alphaF likewise
     * = alpha_34 (Get_alphaF:3066-3067). */

    double T_f0 = pol->prm.T_f0 * Tu;              /* :2916 */
    double x4 = ua_clamp(x4_in, 0.0, 1.0);         /* :2938 */
    double f_st_aF = ua_fst_query(pol, alpha_34);  /* AFI_ComputeAirfoilCoefs at alphaF (:2926) */

    return (f_st_aF - x4) / T_f0;                  /* :2959 */
}

/* ------------------------------------------------------------------ */
/* Steady-state init -- HGM_Steady, UA_OYE branch                      */
/* (UnsteadyAero.f90:2753-2850: x1=x2=0 (:2803-2805), x3=Cl(alpha_34)  */
/* "not used" (:2816-2817), x4 = f_st at alphaF==alpha_34 (:2811-2813, */
/* :2847))                                                             */
/* ------------------------------------------------------------------ */
static double oye_steady_x4(const ua_polar *pol, double chord, double d34_frac,
                            const UA_DllElemInput *u_raw) {
    ua_fixed_input fi = ua_fix_inputs(u_raw);
    double alpha_34 = ua_get_alpha34(fi.vx, fi.vy, u_raw->omega, d34_frac * chord);
    (void)chord;
    return ua_fst_query(pol, alpha_34);
}

/* ------------------------------------------------------------------ */
/* Output -- UA_CalcOutput, UA_OYE branch (UnsteadyAero.f90:3828-3841, */
/* shared setup :3800-3826, CosAlpha/SinAlpha from u%alpha)            */
/* ------------------------------------------------------------------ */
static void oye_output(double x4_in, const ua_polar *pol, double chord, double d34_frac,
                       const UA_DllElemInput *u_raw, UA_DllElemOutput *y) {
    ua_fixed_input fi = ua_fix_inputs(u_raw);

    double alpha_34 = ua_get_alpha34(fi.vx, fi.vy, u_raw->omega, d34_frac * chord);
    double alphaE = alpha_34;                       /* Get_HGM_constants OYE branch */
    double x4 = ua_clamp(x4_in, 0.0, 1.0);          /* :3821 */

    double cl_fs = ua_clfs_query(pol, alphaE);      /* AFI_interpE%FullySeparate (:3824) */
    double Cd_aE = ua_cd_query(pol, alphaE);
    double Cm_aE = ua_cm_query(pol, alphaE);

    /* :3830-3831: fully attached value */
    double alphaE2 = alphaE;
    ua_add_or_sub_2pi(pol->alpha0, &alphaE2);
    double cl_fa = (alphaE2 - pol->alpha0) * pol->Cl_alpha;

    double Cl = x4 * cl_fa + (1.0 - x4) * cl_fs;    /* :3833 */
    double Cd = Cd_aE;                              /* :3834 */
    double Cm = Cm_aE;                              /* :3838 (0 if no Cm column, via ua_cm_query) */

    double CosAlpha = cos(fi.alpha);                /* u%alpha == AC angle == ABI alpha34 field */
    double SinAlpha = sin(fi.alpha);

    y->Cl = Cl;
    y->Cd = Cd;
    y->Cm = Cm;
    y->Cn = Cl * CosAlpha + Cd * SinAlpha;          /* :3840 */
    y->Cc = Cl * SinAlpha - Cd * CosAlpha;          /* :3841 */
}

static void free_ctx(Ctx *c) {
    if (!c) return;
    if (c->polars) {
        for (int32_t k = 0; k < c->n_polars; k++) ua_polar_free(&c->polars[k]);
        free(c->polars);
    }
    free(c->e);
    free(c);
}

/* ------------------------------------------------------------------ */
/* ABI entry points                                                    */
/* ------------------------------------------------------------------ */

UA_DLL_EXPORT int32_t ua_dll_getinfo(UA_DllInfo *info, char *msg, int32_t msg_len) {
    if (ua_check_info_handshake(info, msg, msg_len) != UA_DLL_OK) return -1;
    snprintf(info->model_name, sizeof info->model_name, "Reference Oye (C)");
    info->n_states_per_elem = 1;
    info->caps    = UA_DLL_CAP_PACK;
    info->dt_min  = 0.0;
    info->dt_max  = 0.0;
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_init(const UA_DllInitInput *init, void **ctx, char *msg, int32_t msg_len) {
    if (ua_check_init_handshake(init, msg, msg_len) != UA_DLL_OK) return -1;

    Ctx *c = (Ctx *)calloc(1, sizeof(Ctx));
    if (!c) { ua_msg(msg, msg_len, "ua_dll_init: out of memory"); return -1; }

    c->dt       = init->dt;
    c->d34_frac = init->d_34_to_ac;
    c->n_polars = init->n_polars;
    c->n_elem   = init->n_blades * init->n_nodes_per_blade;

    /* Parse the param file first (per-polar records seeded with defaults). */
    ua_polar_params *prm = (ua_polar_params *)calloc((size_t)(c->n_polars > 0 ? c->n_polars : 1),
                                                     sizeof(ua_polar_params));
    if (!prm) { free_ctx(c); ua_msg(msg, msg_len, "ua_dll_init: out of memory (params)"); return -1; }
    int n_warn = 0;
    if (ua_params_load(init->param_str, init->param_len, prm, c->n_polars,
                        &n_warn, msg, msg_len) != 0) {
        free(prm); free_ctx(c);
        return -1;
    }
    for (int32_t k = 0; k < c->n_polars; k++) {
        const unsigned need = UA_PK_ALPHALOWER | UA_PK_ALPHAUPPER;
        if ((prm[k].set & need) != need) {
            if (msg && msg_len > 0)
                snprintf(msg, (size_t)msg_len,
                         "ua_dll_init (Oye): polar %d is missing required param-file entries "
                         "alphaLower/alphaUpper", k);
            free(prm); free_ctx(c);
            return -1;
        }
    }

    /* Deep-copy polars (ABI: init->polars need not persist past this call)
     * and build the Cl-based separation tables (UA_f_cn false for Oye). */
    c->polars = (ua_polar *)calloc((size_t)(c->n_polars > 0 ? c->n_polars : 1), sizeof(ua_polar));
    if (!c->polars) {
        free(prm); free_ctx(c);
        ua_msg(msg, msg_len, "ua_dll_init: out of memory (polars)");
        return -1;
    }
    for (int32_t k = 0; k < c->n_polars; k++) {
        if (ua_polar_copy(&c->polars[k], &init->polars[k]) != 0) {
            free(prm); free_ctx(c);
            ua_msg(msg, msg_len, "ua_dll_init: out of memory (polar tables)");
            return -1;
        }
        c->polars[k].prm = prm[k];   /* MUST precede the table build: stage 2
                                        of the Cl pipeline reads prm.alphaLower/Upper */
        if (ua_build_septables_on_cl(&c->polars[k]) != 0) {
            free(prm); free_ctx(c);
            ua_msg(msg, msg_len, "ua_dll_init: out of memory (separation tables)");
            return -1;
        }
    }
    free(prm);

    c->e = (Elem *)calloc((size_t)(c->n_elem > 0 ? c->n_elem : 1), sizeof(Elem));
    if (!c->e) {
        free_ctx(c);
        ua_msg(msg, msg_len, "ua_dll_init: out of memory (elements)");
        return -1;
    }
    for (int32_t i = 0; i < c->n_elem; i++) {
        c->e[i].chord       = init->chord[i];
        c->e[i].polar_id    = init->polar_id[i];
        c->e[i].initialized = 0;
        c->e[i].x4          = 0.0;
    }

    *ctx = c;
    if (n_warn > 0 && msg && msg_len > 0) {
        snprintf(msg, (size_t)msg_len, "ua_dll_init: %d unrecognized param-file entries ignored", n_warn);
        return 1; /* warning */
    }
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_update(void *ctx, double t, int64_t step,
                      const UA_DllElemInput *u_t, const UA_DllElemInput *u_tp1,
                      int32_t n_elem, char *msg, int32_t msg_len) {
    Ctx *c = (Ctx *)ctx;
    (void)t; (void)step;
    if (n_elem != c->n_elem) {
        snprintf(msg, (size_t)msg_len, "ua_dll_update: n_elem mismatch (%d != %d)", n_elem, c->n_elem);
        return -1;
    }

    for (int32_t i = 0; i < n_elem; i++) {
        Elem *e = &c->e[i];
        const ua_polar *pol = &c->polars[e->polar_id];

        if (!e->initialized) {
            /* Lazy steady-state init on first touch, using the "t" endpoint
             * input -- mirrors UA_UpdateStates:2531-2533 (u_interp at t). */
            e->x4 = oye_steady_x4(pol, e->chord, c->d34_frac, &u_t[i]);
            e->initialized = 1;
        }

        UA_DllElemInput u_half;
        u_half.U        = 0.5 * (u_t[i].U        + u_tp1[i].U);
        u_half.alpha34  = 0.5 * (u_t[i].alpha34  + u_tp1[i].alpha34);
        u_half.Re       = 0.5 * (u_t[i].Re       + u_tp1[i].Re);
        u_half.UserProp = 0.5 * (u_t[i].UserProp + u_tp1[i].UserProp);
        u_half.v_ac_x   = 0.5 * (u_t[i].v_ac_x   + u_tp1[i].v_ac_x);
        u_half.v_ac_y   = 0.5 * (u_t[i].v_ac_y   + u_tp1[i].v_ac_y);
        u_half.omega    = 0.5 * (u_t[i].omega    + u_tp1[i].omega);

        /* RK4 (UnsteadyAero.f90 UA_RK4:3154+), stage inputs linearly
         * interpolated between endpoints -- identical scheme to hgm_dll.c. */
        double x0 = e->x4, k1, k2, k3, k4;
        k1 = c->dt * oye_deriv(x0,            pol, e->chord, c->d34_frac, &u_t[i]);
        k2 = c->dt * oye_deriv(x0 + 0.5 * k1, pol, e->chord, c->d34_frac, &u_half);
        k3 = c->dt * oye_deriv(x0 + 0.5 * k2, pol, e->chord, c->d34_frac, &u_half);
        k4 = c->dt * oye_deriv(x0 + k3,       pol, e->chord, c->d34_frac, &u_tp1[i]);
        e->x4 = x0 + (k1 + 2.0 * k2 + 2.0 * k3 + k4) / 6.0;

        /* Post-integration safety, UA_UpdateStates:2569 */
        e->x4 = ua_clamp(e->x4, 0.0, 1.0);
    }
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_output(void *ctx, double t, const UA_DllElemInput *u, int32_t n_elem,
                      UA_DllElemOutput *y, char *msg, int32_t msg_len) {
    Ctx *c = (Ctx *)ctx;
    (void)t;
    if (n_elem != c->n_elem) {
        snprintf(msg, (size_t)msg_len, "ua_dll_output: n_elem mismatch (%d != %d)", n_elem, c->n_elem);
        return -1;
    }
    for (int32_t i = 0; i < n_elem; i++) {
        const Elem *e = &c->e[i];
        const ua_polar *pol = &c->polars[e->polar_id];
        if (!e->initialized) {
            /* FirstPass path (UA_CalcOutput:3804-3807): the built-in runs
             * HGM_Steady on a LOCAL copy discarded after the call; ctx is not
             * modified here (ABI: output must not mutate state). */
            double x4_local = oye_steady_x4(pol, e->chord, c->d34_frac, &u[i]);
            oye_output(x4_local, pol, e->chord, c->d34_frac, &u[i], &y[i]);
        } else {
            oye_output(e->x4, pol, e->chord, c->d34_frac, &u[i], &y[i]);
        }
    }
    (void)msg; (void)msg_len;
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_pack(void *ctx, unsigned char *buf, int64_t *n_bytes, char *msg, int32_t msg_len) {
    Ctx *c = (Ctx *)ctx;
    /* Pack format: version byte (2) + n_elem (int32) + for each elem: x4 (double) + initialized flag (1 byte) */
    int64_t needed = 1 + (int64_t)sizeof(int32_t) + (int64_t)c->n_elem * ((int64_t)sizeof(double) + 1);
    if (buf == NULL) {
        *n_bytes = needed;
        return UA_DLL_OK;
    }
    if (*n_bytes < needed) {
        snprintf(msg, (size_t)msg_len, "ua_dll_pack: buffer too small (%lld < %lld)",
                 (long long)*n_bytes, (long long)needed);
        return -1;
    }
    unsigned char *p = buf;
    /* Write version byte */
    unsigned char version = 2;
    memcpy(p, &version, 1); p += 1;
    /* Write n_elem */
    int32_t n = c->n_elem;
    memcpy(p, &n, sizeof(int32_t)); p += sizeof(int32_t);
    /* Write each element's state and initialized flag */
    for (int32_t i = 0; i < c->n_elem; i++) {
        memcpy(p, &c->e[i].x4, sizeof(double));
        p += sizeof(double);
        unsigned char init_flag = (unsigned char)(c->e[i].initialized ? 1 : 0);
        memcpy(p, &init_flag, 1);
        p += 1;
    }
    *n_bytes = needed;
    (void)msg; (void)msg_len;
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_unpack(void *ctx, const unsigned char *buf, int64_t n_bytes, char *msg, int32_t msg_len) {
    Ctx *c = (Ctx *)ctx;
    /* Expected format: version byte (2) + n_elem (int32) + for each elem: x4 (double) + initialized flag (1 byte) */
    int64_t expected = 1 + (int64_t)sizeof(int32_t) + (int64_t)c->n_elem * ((int64_t)sizeof(double) + 1);
    if (n_bytes != expected) {
        snprintf(msg, (size_t)msg_len, "ua_dll_unpack: size mismatch (%lld != %lld)",
                 (long long)n_bytes, (long long)expected);
        return -1;
    }
    const unsigned char *p = buf;
    /* Read and validate version byte */
    unsigned char version;
    memcpy(&version, p, 1); p += 1;
    if (version != 2) {
        snprintf(msg, (size_t)msg_len, "ua_dll_unpack: stale blob (version %d, expected 2)", version);
        return -1;
    }
    /* Read n_elem */
    int32_t n;
    memcpy(&n, p, sizeof(int32_t)); p += sizeof(int32_t);
    if (n != c->n_elem) {
        snprintf(msg, (size_t)msg_len, "ua_dll_unpack: n_elem mismatch (%d != %d)", n, c->n_elem);
        return -1;
    }
    /* Read each element's state and initialized flag */
    for (int32_t i = 0; i < c->n_elem; i++) {
        memcpy(&c->e[i].x4, p, sizeof(double));
        p += sizeof(double);
        unsigned char init_flag;
        memcpy(&init_flag, p, 1);
        p += 1;
        c->e[i].initialized = (init_flag ? 1 : 0);  /* restore the initialized flag from the blob */
    }
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_end(void *ctx, char *msg, int32_t msg_len) {
    (void)msg; (void)msg_len;
    free_ctx((Ctx *)ctx);
    return UA_DLL_OK;
}
