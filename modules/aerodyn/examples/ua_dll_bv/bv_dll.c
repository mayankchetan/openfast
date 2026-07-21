/* bv_dll.c -- Reference implementation of OpenFAST's built-in UA_Mod=7
 * (Boeing-Vertol dynamic-stall model, as used in CACTUS) as a standalone UA
 * user-DLL (UA_Mod=9), ported term-for-term from
 * modules/aerodyn/src/UnsteadyAero.f90 (f/ua-dll branch line numbers cited).
 *
 * Model summary:
 *   - quasi-steady with a lagged angle of attack; NO continuous states.
 *     Discrete states per element: alpha_minus1, alpha_filt_minus1,
 *     alpha_dot, alpha_dot_minus1 (init 0; UnsteadyAero.f90:1077-1080).
 *     Other states: activeL, activeD stall flags (init false; :1082-1083).
 *   - update  : UA_UpdateDiscOtherState_BV (:1905-1983), filterAlpha=.False.
 *               so alpha_filt == alpha_34; VAWT jump guard |d_alpha| > 0.8*pi
 *               keeps the previous alpha_dot (:1958-1963).
 *   - helpers : BV_getAlphas (:1988-2043), BV_getGammas (:2046-2067),
 *               BV_TransA (:2074-2086), BV_delNP (:2089-2118),
 *               BV_alphaE_D (:2121-2147), BV_UpdateActiveStates (:2150-2195).
 *               K1pos=1.0, K1neg=0.5 (:68). umach=0 (incompressible, :2004).
 *   - output  : BV_CalcOutput (:4232-4294): dynamic Cl scaling when activeL,
 *               Cd at lagged-effective alpha when activeD, Cm from the
 *               pitching-flat-plate analogy, Cn/Cc rotated by alpha_50.
 *   - NO FirstPass steady branch for output: UA_CalcOutput's static path
 *     applies only to UAMod < UA_HGM (:3737), so BV_CalcOutput runs from
 *     t=0 with the zero-init states -- mirrored here exactly.
 *
 * Bug-for-bug quirk reproduced: UnsteadyAero.f90:1967 assigns
 * `xd%alpha_dot = alpha_dot` with NO (i,j) index -- a whole-array
 * assignment that clobbers every element's alpha_dot with the most recently
 * updated element's value (latent builtin bug, harmless only for
 * single-element runs). This port models alpha_dot as ONE shared scalar in
 * the context (not per element) so multi-element DLL runs match the builtin
 * exactly, including the VAWT jump guard reading the clobbered value.
 *
 * Airfoil parameters: alpha0 arrives via the ABI; alpha1 (positive stall,
 * rad), alpha2 (negative stall, rad), and tc (relative thickness, the
 * profile-file RelThickness the ABI cannot carry) are REQUIRED entries in
 * the UADLLParamFile (fatal at init if any is missing).
 *
 * Plain C11. No dependencies beyond libm and ua_dll_common.h.
 */
#include "ua_dll_common.h"

/* UnsteadyAero.f90:68 -- K1 coefficients for the BV model */
static const double BV_K1POS = 1.0;
static const double BV_K1NEG = 0.5;

/* ------------------------------------------------------------------ */
/* Per-element state                                                  */
/* ------------------------------------------------------------------ */
typedef struct {
    double  alpha_minus1;       /* xd%alpha_minus1 */
    double  alpha_filt_minus1;  /* xd%alpha_filt_minus1 */
    double  alpha_dot_minus1;   /* xd%alpha_dot_minus1 */
    int32_t activeL, activeD;   /* OtherState%activeL/activeD */
    int32_t first;              /* OtherState%FirstPass */
    double  chord;
    int32_t polar_id;
} Elem;

typedef struct {
    int32_t n_elem;
    double  dt;
    double  d34_frac;
    double  alpha_dot;   /* xd%alpha_dot: ONE value for all elements -- see
                            header note on the whole-array assignment quirk */
    Elem   *e;
    ua_polar *polars;
    int32_t n_polars;
} Ctx;

/* BV_TransA, UnsteadyAero.f90:2074-2086 */
static double bv_trans_a(const ua_polar *pol) {
    const double Fac = 0.9;
    double dalphaMax = Fac * fmin(fabs(pol->prm.alpha1 - pol->alpha0),
                                  fabs(pol->prm.alpha2 - pol->alpha0))
                           / fmax(BV_K1POS, BV_K1NEG);
    return 0.5 * dalphaMax;
}

/* BV_getGammas, UnsteadyAero.f90:2046-2067 (umach = 0, incompressible) */
static void bv_get_gammas(double tc, double *gammaL, double *gammaD) {
    const double umach = 0.0;
    double diff    = 0.06 - tc;
    double smachL  = 0.4 + 5.0 * diff;
    double hmachL  = 0.9 + 2.5 * diff;
    double smachD  = 0.2;
    double hmachD  = 0.7 + 2.5 * diff;
    double gammaxL = 1.4 - 6.0 * diff;
    double gammaxD = 1.0 - 2.5 * diff;
    double dgammaL = gammaxL / (hmachL - smachL);
    double dgammaD = gammaxD / (hmachD - smachD);
    *gammaL = gammaxL - (umach - smachL) * dgammaL;
    *gammaD = gammaxD - (umach - smachD) * dgammaD;
    if (umach < smachD) *gammaD = gammaxD;
}

/* BV_getAlphas, UnsteadyAero.f90:1988-2043. alpha_dot is the element's
 * CURRENT discrete state (xd%alpha_dot). Inputs must already be "fixed". */
static void bv_get_alphas(double alpha_dot, double chord, const ua_polar *pol, double d34_frac,
                          const ua_fixed_input *fi, double omega,
                          double *alpha_34, double *alphaE_L, double *alphaLag_D,
                          double *adotnorm) {
    *alpha_34 = ua_get_alpha34(fi->vx, fi->vy, omega, d34_frac * chord);    /* :2007 */
    *adotnorm = alpha_dot * ua_get_tu(fi->U, chord);                        /* :2010 */

    double dalphaMax = 2.0 * bv_trans_a(pol);                               /* :2016 */

    double gammaL, gammaD;
    bv_get_gammas(pol->prm.tc, &gammaL, &gammaD);                           /* :2019 */

    double dalphaL = gammaL * sqrt(fabs(*adotnorm));                        /* :2023 */
    double dalphaD = gammaD * sqrt(fabs(*adotnorm));                        /* :2024 */
    dalphaL = fmin(dalphaL, dalphaMax);                                     /* :2027 */
    dalphaD = fmin(dalphaD, dalphaMax);                                     /* :2028 */
    if ((*adotnorm) * (*alpha_34 - pol->alpha0) < 0.0) {                    /* :2030 */
        dalphaL *= BV_K1NEG;
        dalphaD *= BV_K1NEG;
    } else {
        dalphaL *= BV_K1POS;
        dalphaD *= BV_K1POS;
    }

    double isgn = (*adotnorm >= 0.0) ? 1.0 : -1.0;  /* Fortran sign(1.,x): +1 at x==0 (:2040) */
    *alphaE_L   = *alpha_34 - dalphaL * isgn;                               /* :2041 */
    *alphaLag_D = *alpha_34 - dalphaD * isgn;                               /* :2042 */
}

/* BV_delNP, UnsteadyAero.f90:2089-2118 */
static void bv_del_np(double adotnorm, double alpha, double alphaLag_D,
                      const ua_polar *pol, int activeD, double *delN, double *delP) {
    double alssP = pol->prm.alpha1;
    double alssN = pol->prm.alpha2;
    if (adotnorm * (alpha - pol->alpha0) < 0.0) {
        if (activeD) {
            *delN = alssN - alphaLag_D;
            *delP = alphaLag_D - alssP;
        } else {
            *delN = 0.0;
            *delP = 0.0;
        }
    } else {
        *delN = alssN - alpha;
        *delP = alpha - alssP;
    }
}

/* BV_alphaE_D, UnsteadyAero.f90:2121-2147 */
static double bv_alphaE_D(double adotnorm, double alpha, double alphaLag_D,
                          const ua_polar *pol, int activeD) {
    double delN, delP;
    bv_del_np(adotnorm, alpha, alphaLag_D, pol, activeD, &delN, &delP);
    double TransA = bv_trans_a(pol);
    if (delN > TransA || delP > TransA)   return alphaLag_D;
    if (delN > 0.0 && delN < TransA)      return alpha + (alphaLag_D - alpha) * delN / TransA;
    if (delP > 0.0 && delP < TransA)      return alpha + (alphaLag_D - alpha) * delP / TransA;
    return alpha;
}

/* BV_UpdateActiveStates, UnsteadyAero.f90:2150-2195 */
static void bv_update_active(double adotnorm, double alpha, double alphaLag_D,
                             double alphaE_L, const ua_polar *pol,
                             int32_t *activeL, int32_t *activeD) {
    double alssP = pol->prm.alpha1;
    double alssN = pol->prm.alpha2;

    if (adotnorm * (alpha - pol->alpha0) < 0.0) {                           /* :2170 */
        if (*activeL && (alphaE_L > alssN && alphaE_L < alssP))
            *activeL = 0;
    } else {
        *activeL = (alpha <= alssN || alpha >= alssP);
    }

    double delN, delP;
    bv_del_np(adotnorm, alpha, alphaLag_D, pol, *activeD, &delN, &delP);    /* :2182 */
    double TransA = bv_trans_a(pol);
    if (delN > TransA || delP > TransA)        *activeD = 1;                /* :2184-2194 */
    else if (delN > 0.0 && delN < TransA)      *activeD = 1;
    else if (delP > 0.0 && delP < TransA)      *activeD = 1;
    else                                       *activeD = 0;
}

/* UA_UpdateDiscOtherState_BV, UnsteadyAero.f90:1905-1983, filterAlpha=.False.
 * Uses the inputs at time t (the built-in interpolates u to t and fixes them
 * before the BV call, UA_UpdateStates:2518-2524,2637-2639). */
static void bv_update_elem(Ctx *c, Elem *e, const ua_polar *pol, double dt,
                           const UA_DllElemInput *u_raw) {
    double d34_frac = c->d34_frac;
    ua_fixed_input fi = ua_fix_inputs(u_raw);
    double alpha_34 = ua_get_alpha34(fi.vx, fi.vy, u_raw->omega, d34_frac * e->chord); /* :1938 */

    double alpha_filt_minus1;
    if (e->first) {                                                          /* :1940-1946 */
        alpha_filt_minus1 = alpha_34;
    } else {
        alpha_filt_minus1 = e->alpha_filt_minus1;
    }
    double alpha_filt_cur = alpha_34;   /* filterAlpha=.False. (:1953) */

    double alpha_dot = (alpha_filt_cur - alpha_filt_minus1) / dt;            /* :1957 */
    if (fabs(alpha_dot * dt) > UA_PI * 0.8) {                                /* :1958-1963 */
        alpha_dot      = c->alpha_dot;  /* previous == the SHARED value (:1961) */
        alpha_filt_cur = alpha_34;
    }
    e->alpha_minus1      = alpha_34;                                         /* :1964 */
    e->alpha_filt_minus1 = alpha_filt_cur;                                   /* :1965 */
    e->alpha_dot_minus1  = c->alpha_dot;                                     /* :1966, reads xd%alpha_dot(i,j) == shared */
    c->alpha_dot         = alpha_dot;                                        /* :1967, WHOLE-ARRAY assignment quirk */

    double a34, alphaE_L, alphaLag_D, adotnorm;
    bv_get_alphas(c->alpha_dot, e->chord, pol, d34_frac, &fi, u_raw->omega,
                  &a34, &alphaE_L, &alphaLag_D, &adotnorm);                  /* :1973 */
    bv_update_active(adotnorm, a34, alphaLag_D, alphaE_L, pol, &e->activeL, &e->activeD);        /* :1976 */

    e->first = 0;  /* OtherState%FirstPass cleared, UA_UpdateStates:2654 */
}

/* BV_CalcOutput, UnsteadyAero.f90:4232-4294 (runs from t=0; no FirstPass
 * static branch for BV). Never mutates the element. */
static void bv_output_elem(const Ctx *c, const Elem *e, const ua_polar *pol,
                           const UA_DllElemInput *u_raw, UA_DllElemOutput *y) {
    double d34_frac = c->d34_frac;
    ua_fixed_input fi = ua_fix_inputs(u_raw);

    double alpha_34, alphaE_L, alphaLag_D, adotnorm;
    bv_get_alphas(c->alpha_dot, e->chord, pol, d34_frac, &fi, u_raw->omega,
                  &alpha_34, &alphaE_L, &alphaLag_D, &adotnorm);             /* :4243, xd%alpha_dot == shared */
    double alphaE_D = bv_alphaE_D(adotnorm, alpha_34, alphaLag_D, pol, e->activeD);                   /* :4244 */

    /* Cl (:4255-4263) */
    double Cl;
    if (e->activeL) {
        Cl = ua_cl_query(pol, alphaE_L) / (alphaE_L - pol->alpha0) * (alpha_34 - pol->alpha0); /* :4258 */
    } else {
        Cl = ua_cl_query(pol, alpha_34);                                     /* :4262 */
    }

    /* Cd at effective drag angle (:4266-4267) */
    double Cd = ua_cd_query(pol, alphaE_D);

    /* Cm via pitching-flat-plate analogy (:4269-4286) */
    double Cm25_stat = pol->Cm ? ua_cm_query(pol, fi.alpha) : 0.0;           /* :4272-4278 */
    double alpha_50 = ua_get_alpha34(fi.vx, fi.vy, u_raw->omega,
                                     (d34_frac - 0.25) * e->chord);          /* Get_Alpha24 (:4280) */
    double Cl50_stat = ua_cl_query(pol, alpha_50);                           /* :4282 */
    double Cl75_stat = ua_cl_query(pol, alpha_34);                           /* :4285 */
    double Cm = Cm25_stat + cos(alpha_50) * (Cl75_stat - Cl50_stat) * 0.25;  /* :4286 */

    y->Cl = Cl;
    y->Cd = Cd;
    y->Cm = Cm;
    y->Cn = Cl * cos(alpha_50) + Cd * sin(alpha_50);                         /* :4291 */
    y->Cc = Cl * sin(alpha_50) - Cd * cos(alpha_50);                         /* :4292 */
#ifdef BV_DLL_DEBUG
    fprintf(stderr, "BVDBG out adot=%.8f adotnorm=%.8f aL=%d aD=%d a34=%.8f aEL=%.8f aLagD=%.8f aED=%.8f Cl=%.8f\n",
            c->alpha_dot, adotnorm, e->activeL, e->activeD, alpha_34, alphaE_L, alphaLag_D, alphaE_D, Cl);
#endif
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
    snprintf(info->model_name, sizeof info->model_name, "Reference Boeing-Vertol (C)");
    info->n_states_per_elem = 4;   /* discrete: alpha_minus1, alpha_filt_minus1, alpha_dot, alpha_dot_minus1 */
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
    /* BV requires alpha1, alpha2 (stall angles, rad) and tc (RelThickness)
     * per polar -- the ABI cannot carry them (see file header). */
    for (int32_t k = 0; k < c->n_polars; k++) {
        const unsigned need = UA_PK_ALPHA1 | UA_PK_ALPHA2 | UA_PK_TC;
        if ((prm[k].set & need) != need) {
            if (msg && msg_len > 0)
                snprintf(msg, (size_t)msg_len,
                         "ua_dll_init (BV): polar %d is missing required param-file entries "
                         "alpha1/alpha2/tc (got mask 0x%x)", k, prm[k].set & need);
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
        /* BV uses only direct table lookups -- no separation tables needed */
        if (ua_polar_copy(&c->polars[k], &init->polars[k]) != 0) {
            free(prm); free_ctx(c);
            ua_msg(msg, msg_len, "ua_dll_init: out of memory (polar tables)");
            return -1;
        }
        c->polars[k].prm = prm[k];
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
        c->e[i].first    = 1;
        /* discrete states + flags zero-init == built-in UA_Init (:1077-1083) */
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
    (void)t; (void)step; (void)u_tp1; /* BV updates from the t-endpoint inputs only */
    if (n_elem != c->n_elem) {
        snprintf(msg, (size_t)msg_len, "ua_dll_update: n_elem mismatch (%d != %d)", n_elem, c->n_elem);
        return -1;
    }
    for (int32_t i = 0; i < n_elem; i++) {
        Elem *e = &c->e[i];
        bv_update_elem(c, e, &c->polars[e->polar_id], c->dt, &u_t[i]);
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
        bv_output_elem(c, e, &c->polars[e->polar_id], &u[i], &y[i]);
    }
    (void)msg; (void)msg_len;
    return UA_DLL_OK;
}

/* Pack layout: int32 n_elem, double alpha_dot (shared -- see whole-array
 * quirk note), then per element 3 doubles (alpha_minus1, alpha_filt_minus1,
 * alpha_dot_minus1) + 3 int32 (activeL, activeD, first). */
UA_DLL_EXPORT int32_t ua_dll_pack(void *ctx, unsigned char *buf, int64_t *n_bytes, char *msg, int32_t msg_len) {
    Ctx *c = (Ctx *)ctx;
    int64_t per = 3 * (int64_t)sizeof(double) + 3 * (int64_t)sizeof(int32_t);
    int64_t needed = (int64_t)sizeof(int32_t) + (int64_t)sizeof(double) + (int64_t)c->n_elem * per;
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
    int32_t n = c->n_elem;
    memcpy(p, &n, sizeof(int32_t)); p += sizeof(int32_t);
    memcpy(p, &c->alpha_dot, sizeof(double)); p += sizeof(double);
    for (int32_t i = 0; i < c->n_elem; i++) {
        const Elem *e = &c->e[i];
        double d[3] = { e->alpha_minus1, e->alpha_filt_minus1, e->alpha_dot_minus1 };
        int32_t l[3] = { e->activeL, e->activeD, e->first };
        memcpy(p, d, sizeof d); p += sizeof d;
        memcpy(p, l, sizeof l); p += sizeof l;
    }
    *n_bytes = needed;
    (void)msg; (void)msg_len;
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_unpack(void *ctx, const unsigned char *buf, int64_t n_bytes, char *msg, int32_t msg_len) {
    Ctx *c = (Ctx *)ctx;
    int64_t per = 3 * (int64_t)sizeof(double) + 3 * (int64_t)sizeof(int32_t);
    int64_t expected = (int64_t)sizeof(int32_t) + (int64_t)sizeof(double) + (int64_t)c->n_elem * per;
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
    memcpy(&c->alpha_dot, p, sizeof(double)); p += sizeof(double);
    for (int32_t i = 0; i < c->n_elem; i++) {
        Elem *e = &c->e[i];
        double d[3]; int32_t l[3];
        memcpy(d, p, sizeof d); p += sizeof d;
        memcpy(l, p, sizeof l); p += sizeof l;
        e->alpha_minus1      = d[0];
        e->alpha_filt_minus1 = d[1];
        e->alpha_dot_minus1  = d[2];
        e->activeL = l[0];
        e->activeD = l[1];
        e->first   = l[2];
    }
    return UA_DLL_OK;
}

UA_DLL_EXPORT int32_t ua_dll_end(void *ctx, char *msg, int32_t msg_len) {
    (void)msg; (void)msg_len;
    free_ctx((Ctx *)ctx);
    return UA_DLL_OK;
}
