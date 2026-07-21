/* hgmv_dll.c -- Reference implementation of OpenFAST's built-in UA_Mod=5
 * (HGMV: HGM with vortex modifications, 5 continuous states) as a standalone
 * UA user-DLL (UA_Mod=9), ported term-for-term from
 * modules/aerodyn/src/UnsteadyAero.f90 and AirfoilInfo.f90 (f/ua-dll branch
 * line numbers cited).
 *
 * Model summary:
 *   - 5 continuous states: x1/x2 downwash memory, x3 lagged Cn (Cnp'),
 *     x4 separation function f'', x5 vortex lift.
 *   - HGMV is a Cn-based (UA_f_cn) model: separation tables are built on
 *     Cn = Cl cos(a) + (Cd - Cd0) sin(a) via the ComputeUA360_* pipeline
 *     (AirfoilInfo.f90:949-961) -- reproduced in ua_dll_common.h
 *     (ua_build_septables_on_cn), anchored by alphaLower/alphaUpper from
 *     the UADLLParamFile (REQUIRED; take them from the built-in run's
 *     .UA.sum). Cd0 (also from the param file or the ABI-derived default)
 *     is used both in the Cn construction and the Cd reconstruction.
 *   - deriv (UA_CalcContStateDeriv:2940-3002): x1/x2 per HGM Eq. 8/9;
 *     x3' = (FullyAttached(alphaE) + pi*TuOmega - x3)/T_p;
 *     x4' = (f_st(alphaF) - x4)/T_f0 with alphaF from the Cn-based
 *     Get_alphaF inverse (:3073-3098);
 *     x5' = cv_dot - x5/(T_V0*Tu) with the vortex-feeding cv_dot active
 *     only while vortexOn (:2978-3002).
 *   - vortex on/off state machine (UA_UpdateStates:2583-2635): activates
 *     when x3 crosses Cn1 (positive) or Cn2 (negative) while BelowThreshold,
 *     records t_vortexBegin and the sign of omega; deactivates when the
 *     vortex age exceeds T_VL*Tu or omega changes sign. Weight is assumed 1
 *     (UA fully on -- guaranteed in the acceptance case; documented limit).
 *   - steady init (HGM_Steady:2829-2848): x1=A1*a34, x2=A2*a34,
 *     x3=FullyAttached(a34), x4=f_st(a34), x5=0.
 *   - output (UA_CalcOutput:3888-3912): cn_circ = x4*fa + (1-x4)*fs + x5;
 *     Cn = cn_circ + pi*TuOmega; Cc static at alphaE; Cl from Cn/Cc;
 *     Cd via Eq. 79 with (u%alpha - alphaE) rotation term; Cm with the
 *     vortex term -0.25*(1-cos(pi*tV_ratio))*x5 (delta_c_mf'' == 0, :3686).
 *   - integration: RK4 with endpoint-interpolated stage inputs (hgm_dll.c
 *     scheme); driver cases pin IntegrationMethod=1.
 *
 * Required UADLLParamFile entries per polar: alphaLower, alphaUpper, Cn1,
 * Cn2 (fatal if missing). Optional: Cd0, T_p, T_f0, T_V0, T_VL, A1/A2/b1/b2.
 *
 * Plain C11. No dependencies beyond libm and ua_dll_common.h.
 */
#include "ua_dll_common.h"

typedef struct {
    double  x[5];
    /* vortex tracking (OtherState, init per UnsteadyAero.f90:1068-1072) */
    double  t_vortexBegin;     /* 0.0 */
    double  SignOfOmega;       /* 1.0 */
    int32_t PositivePressure;  /* true */
    int32_t vortexOn;          /* false */
    int32_t BelowThreshold;    /* true */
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
static void hgmv_constants(const ua_polar *pol, double chord, double d34_frac,
                           const ua_fixed_input *fi, double omega, const double x[5],
                           double *Tu, double *alpha_34, double *alphaE) {
    *Tu = ua_get_tu(fi->U, chord);
    *alpha_34 = ua_get_alpha34(fi->vx, fi->vy, omega, d34_frac * chord);
    *alpha_34 = ua_wrap_pi(*alpha_34);                             /* MPi2Pi (:3036) */
    *alphaE = *alpha_34 * (1.0 - pol->prm.A1 - pol->prm.A2) + x[0] + x[1]; /* Eq. 12 (:3038) */
}

/* UA_CalcContStateDeriv, HGMV branch (:2940-3002). vortexOn etc. are the
 * element's other-states at time t (held fixed through the RK4 stages, as
 * the built-in does -- OtherState is intent(in) in the deriv routine). */
static void hgmv_deriv(const double x_in[5], const Elem *e, const ua_polar *pol,
                       double d34_frac, double dt_unused,
                       const UA_DllElemInput *u_raw, double dxdt[5]) {
    (void)dt_unused;
    ua_fixed_input fi = ua_fix_inputs(u_raw);
    double omega = u_raw->omega;

    double Tu, alpha_34, alphaE;
    hgmv_constants(pol, e->chord, d34_frac, &fi, omega, x_in, &Tu, &alpha_34, &alphaE);

    double T_f0 = pol->prm.T_f0 * Tu;   /* :2916 */
    double T_p  = pol->prm.T_p  * Tu;   /* :2917 */
    double TuOmega = ua_clamp(Tu * omega, -UA_MAX_TU_OMEGA, UA_MAX_TU_OMEGA);

    double x4 = ua_clamp(x_in[3], 0.0, 1.0);   /* :2938 */

    /* Get_alphaF (Cn-based, :3073-3098; MPi2Pi(alphaE) inside) */
    double alphaE_w = ua_wrap_pi(alphaE);
    double alphaF = ua_get_alphaF_cn(pol, x_in[2], alphaE_w);
    double f_st_aF = ua_fst_query(pol, alphaF);

    /* x1/x2 downwash (ShedEffect true; :2940-2945) */
    double a34_x1 = alpha_34;
    if (fabs(pol->prm.A1) > 1e-12) ua_add_or_sub_2pi(x_in[0] / pol->prm.A1, &a34_x1);
    dxdt[0] = -1.0 / Tu * pol->prm.b1 * x_in[0] + pol->prm.b1 * pol->prm.A1 / Tu * a34_x1;
    double a34_x2 = a34_x1;
    if (fabs(pol->prm.A2) > 1e-12) ua_add_or_sub_2pi(x_in[1] / pol->prm.A2, &a34_x2);
    dxdt[1] = -1.0 / Tu * pol->prm.b2 * x_in[1] + pol->prm.b2 * pol->prm.A2 / Tu * a34_x2;

    /* x3/x4 (:2965-2973): Clp is really Cnp -- FullyAttached at alphaE */
    double CnC = ua_cnfa_query(pol, alphaE);
    double Clp = CnC + UA_PI * TuOmega;
    dxdt[2] = (Clp - x_in[2]) / T_p;
    dxdt[3] = (f_st_aF - x4) / T_f0;

    /* x5 vortex (:2978-3002) */
    double cv_dot = 0.0;
    if (e->vortexOn) {
        double aE = ua_wrap_pi(alphaE);   /* MPi2Pi (:2979) */
        double One_Plus_Sqrt_x4 = 1.0 + sqrt(x4);
        double cRate;
        if (aE < pol->alphaBreakLower || aE > pol->alphaBreakUpper) {
            cRate = (pol->CnBreakUpper - pol->CnBreakLower)
                  / (pol->alphaBreakUpper - UA_TWOPI - pol->alphaBreakLower);
        } else if (aE < pol->alphaLower) {
            cRate = (pol->CnBreakLower - pol->c_alphaLower)
                  / (pol->alphaBreakLower - pol->alphaLower);
        } else if (aE < pol->alphaUpper) {
            cRate = (pol->c_alphaLower - pol->c_alphaUpper)
                  / (pol->alphaLower - pol->alphaUpper);
        } else {
            cRate = (pol->c_alphaUpper - pol->CnBreakUpper)
                  / (pol->alphaUpper - pol->alphaBreakUpper);
        }
        double CnC_dot = cRate * omega * (1.0 - pol->prm.A1 - pol->prm.A2) + dxdt[0] + dxdt[1];
        cv_dot = CnC_dot * (1.0 - 0.25 * One_Plus_Sqrt_x4 * One_Plus_Sqrt_x4);
        cv_dot -= CnC * 0.25 * One_Plus_Sqrt_x4 / sqrt(fmax(0.0001, x4)) * dxdt[3];
    }
    dxdt[4] = cv_dot - x_in[4] / (pol->prm.T_V0 * Tu);
}

/* HGM_Steady, HGMV branch (:2803-2848) */
static void hgmv_steady_init(double x[5], const ua_polar *pol, double chord, double d34_frac,
                             const UA_DllElemInput *u_raw) {
    ua_fixed_input fi = ua_fix_inputs(u_raw);
    double alpha_34 = ua_get_alpha34(fi.vx, fi.vy, u_raw->omega, d34_frac * chord);
    alpha_34 = ua_wrap_pi(alpha_34);

    x[0] = pol->prm.A1 * alpha_34;            /* :2807 */
    x[1] = pol->prm.A2 * alpha_34;            /* :2808 */
    double alphaE = alpha_34;                 /* :2811 */
    x[2] = ua_cnfa_query(pol, alphaE);        /* :2831 FullyAttached */
    x[3] = ua_fst_query(pol, alphaE);         /* :2847 */
    x[4] = 0.0;                               /* :2848 */
}

/* Vortex on/off machine, UA_UpdateStates HGMV block (:2583-2635).
 * Runs AFTER integration, with inputs at t and the new x3; weight==1. */
static void hgmv_vortex_update(Elem *e, const ua_polar *pol, double d34_frac,
                               double t, const UA_DllElemInput *u_raw) {
    ua_fixed_input fi = ua_fix_inputs(u_raw);
    double Tu = ua_get_tu(fi.U, e->chord);
    (void)d34_frac;

    if (e->vortexOn) {
        if ((t - e->t_vortexBegin > pol->prm.T_VL * Tu) ||
            (u_raw->omega * e->SignOfOmega < 0.0)) {
            e->vortexOn = 0;
        }
    } else {
        if (e->BelowThreshold &&
            (e->x[2] > pol->prm.Cn1 || e->x[2] < pol->prm.Cn2)) {
            e->BelowThreshold = 0;
            e->vortexOn = 1;
            e->t_vortexBegin = t;
            e->PositivePressure = (e->x[2] > pol->prm.Cn1);
            e->SignOfOmega = (u_raw->omega < 0.0) ? -1.0 : 1.0;
        } else {
            if (!e->BelowThreshold) {
                if (e->PositivePressure)
                    e->BelowThreshold = (e->x[2] < pol->prm.Cn1);
                else
                    e->BelowThreshold = (e->x[2] > pol->prm.Cn2);
            }
        }
    }
}

/* UA_CalcOutput, HGMV branch (:3888-3912; shared setup :3800-3826) */
static void hgmv_output(const Elem *e, const double x_in[5], const ua_polar *pol,
                        double d34_frac, double t,
                        const UA_DllElemInput *u_raw, UA_DllElemOutput *y) {
    ua_fixed_input fi = ua_fix_inputs(u_raw);
    double omega = u_raw->omega;

    double Tu, alpha_34, alphaE;
    hgmv_constants(pol, e->chord, d34_frac, &fi, omega, x_in, &Tu, &alpha_34, &alphaE);
    double TuOmega = ua_clamp(Tu * omega, -UA_MAX_TU_OMEGA, UA_MAX_TU_OMEGA);

    double x4 = ua_clamp(x_in[3], 0.0, 1.0);
    double x5 = x_in[4];

    double fa_aE = ua_cnfa_query(pol, alphaE);
    double fs_cn = ua_cnfs_query(pol, alphaE);
    double f_aE  = ua_fst_query(pol, alphaE);
    double Cl_aE = ua_cl_query(pol, alphaE);
    double Cd_aE = ua_cd_query(pol, alphaE);
    double Cm_aE = ua_cm_query(pol, alphaE);

    double cn_circ = x4 * fa_aE + (1.0 - x4) * fs_cn + x5;   /* :3893 */
    double Cn = cn_circ + UA_PI * TuOmega;                   /* :3894 */

    double Cc = Cl_aE * sin(alphaE) - Cd_aE * cos(alphaE);   /* :3896, static at alphaE */

    double CosAlpha = cos(fi.alpha), SinAlpha = sin(fi.alpha);
    double Cl = Cn * CosAlpha + Cc * SinAlpha;               /* :3898 */

    double delta_c_df_pp = 0.5 * (sqrt(f_aE) - sqrt(x4)) - 0.25 * (f_aE - x4); /* :3900 */
    double alphaE2 = alphaE;
    ua_add_or_sub_2pi(fi.alpha, &alphaE2);                   /* :3901 */
    double Cd = Cd_aE + (fi.alpha - alphaE2) * Cn
              + (Cd_aE - pol->prm.Cd0) * delta_c_df_pp;      /* :3902, Eq. 79 */

    double Cm;
    if (!pol->Cm) {
        Cm = 0.0;                                            /* :3904-3905 */
    } else {
        double tau_vl = (t - e->t_vortexBegin) / Tu;         /* :3907-3908 */
        double tV_ratio = fmin(1.5, tau_vl / pol->prm.T_VL); /* :3909 */
        /* delta_c_mf_primeprime == 0 (parameter, :3686) */
        Cm = Cm_aE - 0.25 * (1.0 - cos(UA_PI * tV_ratio)) * x5; /* :3911 */
    }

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
    snprintf(info->model_name, sizeof info->model_name, "Reference HGMV (C)");
    info->n_states_per_elem = 5;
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
        const unsigned need = UA_PK_ALPHALOWER | UA_PK_ALPHAUPPER | UA_PK_CN1 | UA_PK_CN2;
        if ((prm[k].set & need) != need) {
            if (msg && msg_len > 0)
                snprintf(msg, (size_t)msg_len,
                         "ua_dll_init (HGMV): polar %d is missing required param-file entries "
                         "alphaLower/alphaUpper/Cn1/Cn2", k);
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
        if (!(p->prm.set & UA_PK_CD0_SET)) p->prm.Cd0 = p->Cd0; /* ABI-derived default */
        if (ua_build_septables_on_cn(p, p->prm.Cd0) != 0) {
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
        Elem *e = &c->e[i];
        e->chord    = init->chord[i];
        e->polar_id = init->polar_id[i];
        /* other-state init, UnsteadyAero.f90:1068-1072 */
        e->t_vortexBegin    = 0.0;
        e->SignOfOmega      = 1.0;
        e->PositivePressure = 1;
        e->vortexOn         = 0;
        e->BelowThreshold   = 1;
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
    (void)step;
    if (n_elem != c->n_elem) {
        snprintf(msg, (size_t)msg_len, "ua_dll_update: n_elem mismatch (%d != %d)", n_elem, c->n_elem);
        return -1;
    }

    for (int32_t i = 0; i < n_elem; i++) {
        Elem *e = &c->e[i];
        const ua_polar *pol = &c->polars[e->polar_id];

        if (!e->initialized) {
            hgmv_steady_init(e->x, pol, e->chord, c->d34_frac, &u_t[i]);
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

        hgmv_deriv(x0, e, pol, c->d34_frac, c->dt, &u_t[i], k1);
        for (int j = 0; j < 5; j++) { k1[j] *= c->dt; xt[j] = x0[j] + 0.5 * k1[j]; }
        hgmv_deriv(xt, e, pol, c->d34_frac, c->dt, &u_half, k2);
        for (int j = 0; j < 5; j++) { k2[j] *= c->dt; xt[j] = x0[j] + 0.5 * k2[j]; }
        hgmv_deriv(xt, e, pol, c->d34_frac, c->dt, &u_half, k3);
        for (int j = 0; j < 5; j++) { k3[j] *= c->dt; xt[j] = x0[j] + k3[j]; }
        hgmv_deriv(xt, e, pol, c->d34_frac, c->dt, &u_tp1[i], k4);
        for (int j = 0; j < 5; j++) { k4[j] *= c->dt; }
        for (int j = 0; j < 5; j++)
            e->x[j] = x0[j] + (k1[j] + 2.0 * k2[j] + 2.0 * k3[j] + k4[j]) / 6.0;

        e->x[3] = ua_clamp(e->x[3], 0.0, 1.0);   /* :2569 */

        /* vortex machine with inputs at t (:2583-2635) */
        hgmv_vortex_update(e, pol, c->d34_frac, t, &u_t[i]);
    }
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_output(void *ctx, double t, const UA_DllElemInput *u, int32_t n_elem,
                      UA_DllElemOutput *y, char *msg, int32_t msg_len) {
    Ctx *c = (Ctx *)ctx;
    if (n_elem != c->n_elem) {
        snprintf(msg, (size_t)msg_len, "ua_dll_output: n_elem mismatch (%d != %d)", n_elem, c->n_elem);
        return -1;
    }
    for (int32_t i = 0; i < n_elem; i++) {
        const Elem *e = &c->e[i];
        const ua_polar *pol = &c->polars[e->polar_id];
        if (!e->initialized) {
            /* FirstPass: steady states on a local copy (UA_CalcOutput:3804-3807);
             * ctx not mutated. */
            double x_local[5];
            hgmv_steady_init(x_local, pol, e->chord, c->d34_frac, &u[i]);
            hgmv_output(e, x_local, pol, c->d34_frac, t, &u[i], &y[i]);
        } else {
            hgmv_output(e, e->x, pol, c->d34_frac, t, &u[i], &y[i]);
        }
    }
    (void)msg; (void)msg_len;
    return UA_DLL_OK;
}

/* Pack layout per element: 5 state doubles + t_vortexBegin + SignOfOmega +
 * 3 int32 flags + initialized. */
UA_DLL_EXPORT int32_t ua_dll_pack(void *ctx, unsigned char *buf, int64_t *n_bytes, char *msg, int32_t msg_len) {
    Ctx *c = (Ctx *)ctx;
    int64_t per = 7 * (int64_t)sizeof(double) + 4 * (int64_t)sizeof(int32_t);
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
        const Elem *e = &c->e[i];
        double d[7] = { e->x[0], e->x[1], e->x[2], e->x[3], e->x[4],
                        e->t_vortexBegin, e->SignOfOmega };
        int32_t l[4] = { e->PositivePressure, e->vortexOn, e->BelowThreshold, e->initialized };
        memcpy(p, d, sizeof d); p += sizeof d;
        memcpy(p, l, sizeof l); p += sizeof l;
    }
    *n_bytes = needed;
    (void)msg; (void)msg_len;
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_unpack(void *ctx, const unsigned char *buf, int64_t n_bytes, char *msg, int32_t msg_len) {
    Ctx *c = (Ctx *)ctx;
    int64_t per = 7 * (int64_t)sizeof(double) + 4 * (int64_t)sizeof(int32_t);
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
        Elem *e = &c->e[i];
        double d[7]; int32_t l[4];
        memcpy(d, p, sizeof d); p += sizeof d;
        memcpy(l, p, sizeof l); p += sizeof l;
        e->x[0] = d[0]; e->x[1] = d[1]; e->x[2] = d[2]; e->x[3] = d[3]; e->x[4] = d[4];
        e->t_vortexBegin = d[5]; e->SignOfOmega = d[6];
        e->PositivePressure = l[0]; e->vortexOn = l[1]; e->BelowThreshold = l[2];
        e->initialized = l[3];
    }
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_end(void *ctx, char *msg, int32_t msg_len) {
    (void)msg; (void)msg_len;
    free_ctx((Ctx *)ctx);
    return UA_DLL_OK;
}
