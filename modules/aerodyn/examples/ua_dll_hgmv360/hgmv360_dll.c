/* hgmv360_dll.c -- Reference implementation of OpenFAST's built-in UA_Mod=8
 * (HGMV360: the HGMV continuous formulation adapted for 360-degree polars,
 * 4 active continuous states, no vortex machine) as a standalone UA user-DLL
 * (UA_Mod=9), ported term-for-term from modules/aerodyn/src/UnsteadyAero.f90
 * and AirfoilInfo.f90 (f/ua-dll branch line numbers cited).
 *
 * Model summary:
 *   - continuous states x1/x2 (downwash memory), x3 (lagged Cn), x4
 *     (separation function); x5 exists but its derivative is forced zero
 *     (UnsteadyAero.f90:2975-2976) -- carried here for pack parity only.
 *   - Cn-based (UA_f_cn) separation tables via the ComputeUA360_* pipeline
 *     (shared ua_build_septables_on_cn) with **Cd0 forced to 0** in the Cn
 *     construction (AirfoilInfo.f90:954,968-972).
 *   - deriv (UA_CalcContStateDeriv:2940-2976): x1/x2 per HGM Eq. 8/9;
 *     x3' = (FullyAttached(alphaE) + pi*TuOmega - x3)/T_p;
 *     x4' = (f_st(alphaF) - x4)/T_f0, alphaF via Cn-based Get_alphaF
 *     (:3073-3098); x5' = 0.
 *   - steady init (HGM_Steady:2803-2848): x1=A1*a34, x2=A2*a34,
 *     x3=FullyAttached(a34), x4=f_st(a34), x5=0.
 *   - output (UA_CalcOutput:3843-3862):
 *       Cn = x4*fa(alphaE) + (1-x4)*fs(alphaE) + pi*TuOmega
 *       Cc = Cl_static(alphaE)*sin(u%alpha) - Cd_static(alphaE)*cos(u%alpha)
 *       Cl = Cn*cos(u%alpha) + Cc*sin(u%alpha)
 *       Cd = Cd_static(alphaF)          (alphaF from Get_alphaF at x3)
 *       Cm = Cm_static(alphaE) - pi/2*TuOmega   (delta_c_mf'' == 0, :3686)
 *   - integration: RK4 with endpoint-interpolated stage inputs; the driver
 *     cases pin IntegrationMethod=1.
 *
 * Required UADLLParamFile entries per polar: alphaLower, alphaUpper (the
 * post-snap values from the built-in run's .UA.sum). Optional: T_p, T_f0,
 * A1/A2/b1/b2. Cd0 is NOT consulted (forced 0 for the Cn build; the output
 * equations of HGMV360 don't use Cd0).
 *
 * Plain C11. No dependencies beyond libm and ua_dll_common.h.
 */
#include "ua_dll_common.h"

typedef struct {
    double  x[5];      /* x5 carried but inert (deriv forced 0) */
    double  chord;
    int32_t polar_id;
    int32_t initialized;
} Elem;

typedef struct {
    int32_t n_elem;
    double  dt;
    double  d34_frac;
    Elem   *e;
    ua_polar *polars;
    int32_t n_polars;
} Ctx;

/* Get_HGM_constants (UnsteadyAero.f90:3011-3044), ShedEffect path */
static void hgmv360_constants(const ua_polar *pol, double chord, double d34_frac,
                              const ua_fixed_input *fi, double omega, const double x[5],
                              double *Tu, double *alpha_34, double *alphaE) {
    *Tu = ua_get_tu(fi->U, chord);
    *alpha_34 = ua_get_alpha34(fi->vx, fi->vy, omega, d34_frac * chord);
    *alpha_34 = ua_wrap_pi(*alpha_34);                                 /* MPi2Pi (:3036) */
    *alphaE = *alpha_34 * (1.0 - pol->prm.A1 - pol->prm.A2) + x[0] + x[1]; /* Eq. 12 */
}

/* UA_CalcContStateDeriv, HGMV360 branch (:2940-2976) */
static void hgmv360_deriv(const double x_in[5], const ua_polar *pol, double chord,
                          double d34_frac, const UA_DllElemInput *u_raw, double dxdt[5]) {
    ua_fixed_input fi = ua_fix_inputs(u_raw);
    double omega = u_raw->omega;

    double Tu, alpha_34, alphaE;
    hgmv360_constants(pol, chord, d34_frac, &fi, omega, x_in, &Tu, &alpha_34, &alphaE);

    double T_f0 = pol->prm.T_f0 * Tu;   /* :2916 */
    double T_p  = pol->prm.T_p  * Tu;   /* :2917 */
    double TuOmega = ua_clamp(Tu * omega, -UA_MAX_TU_OMEGA, UA_MAX_TU_OMEGA);

    double x4 = ua_clamp(x_in[3], 0.0, 1.0);

    double alphaE_w = ua_wrap_pi(alphaE);                    /* MPi2Pi in Get_alphaF (:3074) */
    double alphaF = ua_get_alphaF_cn(pol, x_in[2], alphaE_w);
    double f_st_aF = ua_fst_query(pol, alphaF);

    double a34_x1 = alpha_34;
    if (fabs(pol->prm.A1) > 1e-12) ua_add_or_sub_2pi(x_in[0] / pol->prm.A1, &a34_x1);
    dxdt[0] = -1.0 / Tu * pol->prm.b1 * x_in[0] + pol->prm.b1 * pol->prm.A1 / Tu * a34_x1;
    double a34_x2 = a34_x1;
    if (fabs(pol->prm.A2) > 1e-12) ua_add_or_sub_2pi(x_in[1] / pol->prm.A2, &a34_x2);
    dxdt[1] = -1.0 / Tu * pol->prm.b2 * x_in[1] + pol->prm.b2 * pol->prm.A2 / Tu * a34_x2;

    double Clp = ua_cnfa_query(pol, alphaE) + UA_PI * TuOmega;  /* :2971 (really Cnp) */
    dxdt[2] = (Clp - x_in[2]) / T_p;
    dxdt[3] = (f_st_aF - x4) / T_f0;
    dxdt[4] = 0.0;                                            /* :2975-2976 */
}

/* HGM_Steady, HGMV/HGMV360 branch (:2803-2848) */
static void hgmv360_steady_init(double x[5], const ua_polar *pol, double chord,
                                double d34_frac, const UA_DllElemInput *u_raw) {
    ua_fixed_input fi = ua_fix_inputs(u_raw);
    double alpha_34 = ua_get_alpha34(fi.vx, fi.vy, u_raw->omega, d34_frac * chord);
    alpha_34 = ua_wrap_pi(alpha_34);
    x[0] = pol->prm.A1 * alpha_34;
    x[1] = pol->prm.A2 * alpha_34;
    x[2] = ua_cnfa_query(pol, alpha_34);
    x[3] = ua_fst_query(pol, alpha_34);
    x[4] = 0.0;
}

/* UA_CalcOutput, HGMV360 branch (:3843-3862; shared setup :3800-3826) */
static void hgmv360_output(const double x_in[5], const ua_polar *pol, double chord,
                           double d34_frac, const UA_DllElemInput *u_raw,
                           UA_DllElemOutput *y) {
    ua_fixed_input fi = ua_fix_inputs(u_raw);
    double omega = u_raw->omega;

    double Tu, alpha_34, alphaE;
    hgmv360_constants(pol, chord, d34_frac, &fi, omega, x_in, &Tu, &alpha_34, &alphaE);
    double TuOmega = ua_clamp(Tu * omega, -UA_MAX_TU_OMEGA, UA_MAX_TU_OMEGA);

    double x4 = ua_clamp(x_in[3], 0.0, 1.0);

    double fa_aE = ua_cnfa_query(pol, alphaE);
    double fs_aE = ua_cnfs_query(pol, alphaE);
    double Cl_aE = ua_cl_query(pol, alphaE);
    double Cd_aE = ua_cd_query(pol, alphaE);
    double Cm_aE = ua_cm_query(pol, alphaE);

    double CosAlpha = cos(fi.alpha), SinAlpha = sin(fi.alpha);

    double Cn = x4 * fa_aE + (1.0 - x4) * fs_aE + UA_PI * TuOmega;  /* :3845 */
    double Cc = Cl_aE * SinAlpha - Cd_aE * CosAlpha;                /* :3847 */
    double Cl = Cn * CosAlpha + Cc * SinAlpha;                      /* :3849 */

    double alphaE_w = ua_wrap_pi(alphaE);                           /* Get_alphaF wraps (:3074) */
    double alphaF = ua_get_alphaF_cn(pol, x_in[2], alphaE_w);       /* :3851 */
    double Cd = ua_cd_query(pol, alphaF);                           /* :3855 */

    double Cm = pol->Cm ? (Cm_aE - UA_PIBY2 * TuOmega) : 0.0;       /* :3857-3861, dc_mf''=0 */

    y->Cn = Cn; y->Cc = Cc; y->Cl = Cl; y->Cd = Cd; y->Cm = Cm;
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
    snprintf(info->model_name, sizeof info->model_name, "Reference HGMV360 (C)");
    info->n_states_per_elem = 4;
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
                         "ua_dll_init (HGMV360): polar %d is missing required param-file "
                         "entries alphaLower/alphaUpper", k);
            free(prm); free_ctx(c);
            return -1;
        }
    }

    c->polars = (ua_polar *)calloc((size_t)(c->n_polars > 0 ? c->n_polars : 1), sizeof(ua_polar));
    if (!c->polars) {
        free(prm); free_ctx(c);
        ua_msg(msg, msg_len, "ua_dll_init: out of memory (polars)");
        return -1;
    }
    for (int32_t k = 0; k < c->n_polars; k++) {
        ua_polar *p = &c->polars[k];
        if (ua_polar_copy(p, &init->polars[k]) != 0) {
            free(prm); free_ctx(c);
            ua_msg(msg, msg_len, "ua_dll_init: out of memory (polar tables)");
            return -1;
        }
        p->prm = prm[k];
        /* HGMV360: Cd0 forced to 0 in the Cn construction (AirfoilInfo.f90:954) */
        if (ua_build_septables_on_cn(p, 0.0) != 0) {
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
        c->e[i].chord    = init->chord[i];
        c->e[i].polar_id = init->polar_id[i];
    }

    *ctx = c;
    if (n_warn > 0 && msg && msg_len > 0) {
        snprintf(msg, (size_t)msg_len, "ua_dll_init: %d unrecognized param-file entries ignored", n_warn);
        return 1;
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
            hgmv360_steady_init(e->x, pol, e->chord, c->d34_frac, &u_t[i]);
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

        double x0[5], xt[5], k1[5], k2[5], k3[5], k4[5];
        memcpy(x0, e->x, sizeof x0);
        hgmv360_deriv(x0, pol, e->chord, c->d34_frac, &u_t[i], k1);
        for (int j = 0; j < 5; j++) { k1[j] *= c->dt; xt[j] = x0[j] + 0.5 * k1[j]; }
        hgmv360_deriv(xt, pol, e->chord, c->d34_frac, &u_half, k2);
        for (int j = 0; j < 5; j++) { k2[j] *= c->dt; xt[j] = x0[j] + 0.5 * k2[j]; }
        hgmv360_deriv(xt, pol, e->chord, c->d34_frac, &u_half, k3);
        for (int j = 0; j < 5; j++) { k3[j] *= c->dt; xt[j] = x0[j] + k3[j]; }
        hgmv360_deriv(xt, pol, e->chord, c->d34_frac, &u_tp1[i], k4);
        for (int j = 0; j < 5; j++) { k4[j] *= c->dt; }
        for (int j = 0; j < 5; j++)
            e->x[j] = x0[j] + (k1[j] + 2.0 * k2[j] + 2.0 * k3[j] + k4[j]) / 6.0;

        e->x[3] = ua_clamp(e->x[3], 0.0, 1.0);   /* :2569 */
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
            double x_local[5];
            hgmv360_steady_init(x_local, pol, e->chord, c->d34_frac, &u[i]);
            hgmv360_output(x_local, pol, e->chord, c->d34_frac, &u[i], &y[i]);
        } else {
            hgmv360_output(e->x, pol, e->chord, c->d34_frac, &u[i], &y[i]);
        }
    }
    (void)msg; (void)msg_len;
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_pack(void *ctx, unsigned char *buf, int64_t *n_bytes, char *msg, int32_t msg_len) {
    Ctx *c = (Ctx *)ctx;
    int64_t per = 5 * (int64_t)sizeof(double) + (int64_t)sizeof(int32_t);
    int64_t needed = (int64_t)sizeof(int32_t) + (int64_t)c->n_elem * per;
    if (buf == NULL) { *n_bytes = needed; return UA_DLL_OK; }
    if (*n_bytes < needed) {
        snprintf(msg, (size_t)msg_len, "ua_dll_pack: buffer too small (%lld < %lld)",
                 (long long)*n_bytes, (long long)needed);
        return -1;
    }
    unsigned char *p = buf;
    int32_t n = c->n_elem;
    memcpy(p, &n, sizeof(int32_t)); p += sizeof(int32_t);
    for (int32_t i = 0; i < c->n_elem; i++) {
        memcpy(p, c->e[i].x, 5 * sizeof(double)); p += 5 * sizeof(double);
        memcpy(p, &c->e[i].initialized, sizeof(int32_t)); p += sizeof(int32_t);
    }
    *n_bytes = needed;
    (void)msg; (void)msg_len;
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_unpack(void *ctx, const unsigned char *buf, int64_t n_bytes, char *msg, int32_t msg_len) {
    Ctx *c = (Ctx *)ctx;
    int64_t per = 5 * (int64_t)sizeof(double) + (int64_t)sizeof(int32_t);
    int64_t expected = (int64_t)sizeof(int32_t) + (int64_t)c->n_elem * per;
    if (n_bytes != expected) {
        snprintf(msg, (size_t)msg_len, "ua_dll_unpack: size mismatch (%lld != %lld)",
                 (long long)n_bytes, (long long)expected);
        return -1;
    }
    const unsigned char *p = buf;
    int32_t n;
    memcpy(&n, p, sizeof(int32_t)); p += sizeof(int32_t);
    if (n != c->n_elem) {
        snprintf(msg, (size_t)msg_len, "ua_dll_unpack: n_elem mismatch (%d != %d)", n, c->n_elem);
        return -1;
    }
    for (int32_t i = 0; i < c->n_elem; i++) {
        memcpy(c->e[i].x, p, 5 * sizeof(double)); p += 5 * sizeof(double);
        memcpy(&c->e[i].initialized, p, sizeof(int32_t)); p += sizeof(int32_t);
    }
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_end(void *ctx, char *msg, int32_t msg_len) {
    (void)msg; (void)msg_len;
    free_ctx((Ctx *)ctx);
    return UA_DLL_OK;
}
