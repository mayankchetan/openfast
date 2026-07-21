/* ua_dll_common.h -- shared helpers for the reference UA user-DLL examples
 * (ua_oye, ua_bv, ua_hgmv, ua_hgmv360).
 *
 * Header-only, plain C11, no dependencies beyond libm. Everything here is a
 * verbatim extraction of the corresponding hgm_dll.c helpers (which remain
 * duplicated there by design -- hgm_dll.c is the frozen, fully self-contained
 * reference for the UA_Mod=9 ABI and is not refactored to use this header).
 * Each formula cites its Fortran origin; line numbers refer to the f/ua-dll
 * branch sources.
 *
 * Additions beyond hgm_dll.c:
 *   - ua_params_*: parser for the UADLLParamFile schema (per-polar UA
 *     parameters the ABI does not carry -- stall angles, time constants,
 *     vortex constants, breakpoints). See ua_params_parse() below.
 */
#ifndef UA_DLL_COMMON_H
#define UA_DLL_COMMON_H

#include "ua_dll_api.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <ctype.h>

/* ------------------------------------------------------------------ */
/* Constants (all cite their Fortran origin)                          */
/* ------------------------------------------------------------------ */
static const double UA_PI     = 3.14159265358979323846;
static const double UA_TWOPI  = 6.28318530717958647692;
static const double UA_PIBY2  = 1.57079632679489661923;
static const double UA_D2R    = 3.14159265358979323846 / 180.0;

/* UnsteadyAero.f90:67 -- floor on relative velocity so UA math doesn't blow up */
static const double UA_U_MIN_C = 0.01;
/* UnsteadyAero.f90 MaxTuOmega -- safety clamp on Tu*omega */
static const double UA_MAX_TU_OMEGA = 1.5;
/* AirfoilInfo.f90:878 -- alpha range used to hunt for default Cd0 */
static const double UA_LIMIT_ALPHA_RANGE = 20.0 * 3.14159265358979323846 / 180.0;

/* AirfoilInfo.f90:901-909 CalculateUACoeffs "Set to default values:" block */
static const double UA_T_F0_DEFAULT = 3.00;
static const double UA_T_P_DEFAULT  = 1.70;
static const double UA_T_V0_DEFAULT = 6.00;  /* AirfoilInfo.f90:902 */
static const double UA_T_VL_DEFAULT = 11.0;  /* AirfoilInfo.f90:904 */
static const double UA_B1_DEFAULT   = 0.14;
static const double UA_B2_DEFAULT   = 0.53;
static const double UA_A1_DEFAULT   = 0.30;
static const double UA_A2_DEFAULT   = 0.70;

/* ------------------------------------------------------------------ */
/* Small numeric helpers                                              */
/* ------------------------------------------------------------------ */

/* NWTC_Num.f90 MPi2Pi_R8: wrap angle to (-pi, pi] */
static inline double ua_wrap_pi(double angle) {
    double a = fmod(angle, UA_TWOPI);
    if (a < 0.0) a += UA_TWOPI;      /* now in [0, 2pi) -- MODULO semantics */
    if (a > UA_PI) a -= UA_TWOPI;
    return a;
}

/* NWTC_Num.f90:328-362 AddOrSub2Pi_R8: nudge *new_angle by multiples of 2*pi
 * until it is within pi of old_angle (Fortran INTENT(INOUT) NewAngle). */
static inline void ua_add_or_sub_2pi(double old_angle, double *new_angle) {
    double del = old_angle - *new_angle;
    int n = (int)(del / UA_TWOPI);
    *new_angle += (double)n * UA_TWOPI;
    del = old_angle - *new_angle;
    for (int i = 0; i < 10 && fabs(del) > UA_PI && fabs(old_angle - *new_angle) > 1e-12; i++) {
        *new_angle += (del >= 0.0 ? UA_TWOPI : -UA_TWOPI);
        del = old_angle - *new_angle;
    }
}

/* Clip + linear interpolation over a table. AirfoilInfo uses cubic-spline
 * interpolation (CubicSplineInterpM); clip+lerp is the documented fidelity
 * gap shared with hgm_dll.c (abs-floor ~1e-5 on Cd in the acceptance case). */
static inline double ua_interp1(const double *x, const double *y, int32_t n, double xi) {
    if (n <= 0) return 0.0;
    if (n == 1 || xi <= x[0]) return y[0];
    if (xi >= x[n - 1]) return y[n - 1];
    int32_t lo = 0, hi = n - 1;
    while (hi - lo > 1) {
        int32_t mid = (lo + hi) / 2;
        if (x[mid] <= xi) lo = mid; else hi = mid;
    }
    double t = (xi - x[lo]) / (x[hi] - x[lo]);
    return y[lo] + t * (y[hi] - y[lo]);
}

/* NWTC_Num.f90 InterpExtrapStp (2-4 point breakpoint tables): linear interp
 * WITH extrapolation beyond the end points (unlike ua_interp1, which clips).
 * Used by Get_alphaF's Cn->alpha inverse lookups (UnsteadyAero.f90:3083-3097). */
static inline double ua_interp_extrap(const double *x, const double *y, int32_t n, double xi) {
    if (n <= 1) return (n == 1) ? y[0] : 0.0;
    int32_t lo = 0;
    if (xi >= x[n - 2]) lo = n - 2;
    else if (xi > x[0]) {
        int32_t hi = n - 1;
        while (hi - lo > 1) {
            int32_t mid = (lo + hi) / 2;
            if (x[mid] <= xi) lo = mid; else hi = mid;
        }
    }
    double t = (xi - x[lo]) / (x[lo + 1] - x[lo]);
    return y[lo] + t * (y[lo + 1] - y[lo]);
}

static inline double ua_clamp(double v, double lo, double hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* ------------------------------------------------------------------ */
/* Message helper                                                     */
/* ------------------------------------------------------------------ */
static inline void ua_msg(char *msg, int32_t msg_len, const char *text) {
    if (msg && msg_len > 0) snprintf(msg, (size_t)msg_len, "%s", text);
}

/* ------------------------------------------------------------------ */
/* UADLLParamFile parser                                              */
/*                                                                    */
/* Schema (plain text, '#' comments, case-insensitive keys):          */
/*     A1 0.30            # global default                            */
/*     polar 0            # 0-based id matching UA_DllInitInput.polar_id */
/*       alpha1 0.2618    # rad                                       */
/*       T_f0   3.0                                                   */
/*     end                                                            */
/* Global keys before any 'polar' block set defaults for all polars;  */
/* keys inside a block override for that polar. Unknown keys warn.    */
/* ------------------------------------------------------------------ */

typedef struct {
    /* HGM-family time constants + downwash coefficients */
    double A1, A2, b1, b2, T_f0, T_p;
    /* HGMV vortex constants */
    double T_V0, T_VL, Cn1, Cn2, x_cp_bar;
    /* BV */
    double alpha1, alpha2, tc;
    /* Cn construction (HGMV; HGMV360 forces 0) */
    double Cd0;
    /* HGMV/HGMV360 breakpoints (from the builtin .UA.sum) */
    double alphaLower, alphaUpper, c_alphaLower, c_alphaUpper;
    double CnBreakLower, CnBreakUpper, alphaBreakLower, alphaBreakUpper;
    /* which fields appeared explicitly (bitmask, UA_PK_*) */
    unsigned set;
} ua_polar_params;

enum {
    UA_PK_ALPHA1 = 1u << 0, UA_PK_ALPHA2 = 1u << 1, UA_PK_TC = 1u << 2,
    UA_PK_CN1 = 1u << 3, UA_PK_CN2 = 1u << 4,
    UA_PK_ALPHALOWER = 1u << 5, UA_PK_ALPHAUPPER = 1u << 6,
    UA_PK_CALPHALOWER = 1u << 7, UA_PK_CALPHAUPPER = 1u << 8,
    UA_PK_CNBREAKLOWER = 1u << 9, UA_PK_CNBREAKUPPER = 1u << 10,
    UA_PK_ALPHABREAKLOWER = 1u << 11, UA_PK_ALPHABREAKUPPER = 1u << 12,
    UA_PK_CD0_SET = 1u << 13
};

static inline void ua_params_defaults(ua_polar_params *p) {
    memset(p, 0, sizeof *p);
    p->A1 = UA_A1_DEFAULT;  p->A2 = UA_A2_DEFAULT;
    p->b1 = UA_B1_DEFAULT;  p->b2 = UA_B2_DEFAULT;
    p->T_f0 = UA_T_F0_DEFAULT; p->T_p = UA_T_P_DEFAULT;
    p->T_V0 = UA_T_V0_DEFAULT; p->T_VL = UA_T_VL_DEFAULT;
    p->x_cp_bar = 0.2;  /* AirfoilInfo.f90 default x_cp_bar */
}

static inline int ua_params_key_eq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return *a == '\0' && *b == '\0';
}

/* Apply one key/value to a param record. Returns 1 if recognized. */
static inline int ua_params_apply(ua_polar_params *p, const char *key, double val) {
    struct { const char *name; double *field; unsigned bit; } map[] = {
        {"A1", &p->A1, 0}, {"A2", &p->A2, 0}, {"b1", &p->b1, 0}, {"b2", &p->b2, 0},
        {"T_f0", &p->T_f0, 0}, {"T_p", &p->T_p, 0},
        {"T_V0", &p->T_V0, 0}, {"T_VL", &p->T_VL, 0},
        {"Cn1", &p->Cn1, UA_PK_CN1}, {"Cn2", &p->Cn2, UA_PK_CN2},
        {"x_cp_bar", &p->x_cp_bar, 0},
        {"alpha1", &p->alpha1, UA_PK_ALPHA1}, {"alpha2", &p->alpha2, UA_PK_ALPHA2},
        {"tc", &p->tc, UA_PK_TC},
        {"Cd0", &p->Cd0, UA_PK_CD0_SET},
        {"alphaLower", &p->alphaLower, UA_PK_ALPHALOWER},
        {"alphaUpper", &p->alphaUpper, UA_PK_ALPHAUPPER},
        {"c_alphaLower", &p->c_alphaLower, UA_PK_CALPHALOWER},
        {"c_alphaUpper", &p->c_alphaUpper, UA_PK_CALPHAUPPER},
        {"CnBreakLower", &p->CnBreakLower, UA_PK_CNBREAKLOWER},
        {"CnBreakUpper", &p->CnBreakUpper, UA_PK_CNBREAKUPPER},
        {"alphaBreakLower", &p->alphaBreakLower, UA_PK_ALPHABREAKLOWER},
        {"alphaBreakUpper", &p->alphaBreakUpper, UA_PK_ALPHABREAKUPPER},
    };
    for (size_t k = 0; k < sizeof map / sizeof map[0]; k++) {
        if (ua_params_key_eq(key, map[k].name)) {
            *map[k].field = val;
            p->set |= map[k].bit;
            return 1;
        }
    }
    return 0;
}

/* Portable in-place tokenizer (strtok_r is POSIX, absent from MSVC's C
 * runtime). Splits *sp at any delimiter in delims; returns NULL at end. */
static inline char *ua_strtok(char **sp, const char *delims) {
    char *s = *sp;
    if (!s) return NULL;
    while (*s && strchr(delims, *s)) s++;
    if (!*s) { *sp = NULL; return NULL; }
    char *tok = s;
    while (*s && !strchr(delims, *s)) s++;
    if (*s) { *s = '\0'; *sp = s + 1; } else { *sp = NULL; }
    return tok;
}

/* Parse param_str (length param_len; may be empty) into out[n_polars].
 * Order-independent semantics: global keys (outside any block) set defaults
 * for ALL polars; 'polar <id>' ... 'end' blocks override per polar,
 * regardless of where the globals appear in the file. Implemented as two
 * passes (globals, then blocks) so a global key after a block cannot clobber
 * that block's explicit value. Returns 0 on success, -1 on hard error (bad
 * polar id). Unrecognized keys are counted in *n_warn (never fatal). */
static inline int ua_params_parse(const char *param_str, int32_t param_len,
                                  ua_polar_params *out, int32_t n_polars,
                                  int *n_warn, char *msg, int32_t msg_len) {
    ua_polar_params global;
    ua_params_defaults(&global);
    for (int32_t k = 0; k < n_polars; k++) out[k] = global;
    if (n_warn) *n_warn = 0;
    if (!param_str || param_len <= 0) return 0;

    for (int pass = 0; pass < 2; pass++) {
        /* fresh NUL-terminated working copy per pass (tokenizing mutates it;
         * param_str need not be terminated) */
        char *buf = (char *)malloc((size_t)param_len + 1);
        if (!buf) { ua_msg(msg, msg_len, "ua_params_parse: out of memory"); return -1; }
        memcpy(buf, param_str, (size_t)param_len);
        buf[param_len] = '\0';

        ua_polar_params *cur = NULL;   /* non-NULL only inside a polar block */
        char *lines = buf;
        for (char *line = ua_strtok(&lines, "\r\n"); line;
             line = ua_strtok(&lines, "\r\n")) {
            char *hash = strchr(line, '#');
            if (hash) *hash = '\0';
            char *toks = line;
            /* Process multiple key/value pairs per line (loop until line exhausted) */
            char *key;
            while ((key = ua_strtok(&toks, " \t")) != NULL) {
                if (ua_params_key_eq(key, "end")) {
                    cur = NULL;
                    continue;  /* Continue parsing more pairs on this line */
                }
                char *valstr = ua_strtok(&toks, " \t");
                if (!valstr) {
                    if (n_warn && pass == 0) (*n_warn)++;
                    break;  /* No value for this key; stop processing this line */
                }
                if (ua_params_key_eq(key, "polar")) {
                    char *endp = NULL;
                    long id = strtol(valstr, &endp, 10);
                    if (endp == valstr || *endp != '\0' || id < 0 || id >= (long)n_polars) {
                        if (msg && msg_len > 0)
                            snprintf(msg, (size_t)msg_len,
                                     "ua_params_parse: bad polar id '%s' (valid: 0..%d)", valstr, n_polars - 1);
                        free(buf);
                        return -1;
                    }
                    cur = &out[id];
                    continue;  /* Continue parsing more pairs on this line */
                }
                /* pass 0: apply only global keys (to every polar);
                 * pass 1: apply only block keys (to that polar) */
                int in_block = (cur != NULL);
                if (in_block != pass) {
                    /* still validate key spelling on the pass that skips it? No:
                     * each line is validated exactly once, on its own pass. */
                    continue;  /* Continue parsing more pairs on this line */
                }
                /* Parse number with strict validation; malformed values error out */
                char *endp = NULL;
                double val = strtod(valstr, &endp);
                if (endp == valstr || (*endp != '\0' && !isspace((unsigned char)*endp))) {
                    if (msg && msg_len > 0)
                        snprintf(msg, (size_t)msg_len,
                                 "ua_params_parse: malformed number '%s' for key '%s'", valstr, key);
                    free(buf);
                    return -1;
                }
                int known;
                if (in_block) {
                    known = ua_params_apply(cur, key, val);
                } else {
                    known = 1;
                    for (int32_t k = 0; k < n_polars; k++)
                        known = ua_params_apply(&out[k], key, val);
                    if (n_polars == 0) known = ua_params_apply(&global, key, val); /* validate spelling */
                }
                if (!known && n_warn) (*n_warn)++;
            }
        }
        free(buf);
    }
    return 0;
}

/* The UA_Mod=9 bridge passes the input-file UADLLParamFile entry to the DLL
 * VERBATIM as an opaque string (UA_Dll.f90: paramStr = InitInp%UA_DLL_ParamFile,
 * no file I/O, no PriPath) -- interpreting it is the DLL's job. These reference
 * DLLs treat it as a PATH to a parameter file (relative paths resolve against
 * the process working directory, i.e. the run directory for the drivers). If
 * the path cannot be opened, the string is parsed directly as inline parameter
 * text, so both `UADLLParamFile "params.txt"` and an inline one-liner like
 * `UADLLParamFile "alpha1 0.26 alpha2 -0.26 tc 0.21"` (single line only) work.
 * Returns 0 ok, -1 fatal (parse error or unreadable-but-existing file). */
static inline int ua_params_load(const char *param_str, int32_t param_len,
                                 ua_polar_params *out, int32_t n_polars,
                                 int *n_warn, char *msg, int32_t msg_len) {
    /* trim leading/trailing whitespace of the raw string */
    while (param_len > 0 && (param_str[0] == ' ' || param_str[0] == '\t')) { param_str++; param_len--; }
    while (param_len > 0 && (param_str[param_len-1] == ' ' || param_str[param_len-1] == '\t' ||
                             param_str[param_len-1] == '\r' || param_str[param_len-1] == '\n')) param_len--;
    if (param_len <= 0)
        return ua_params_parse(NULL, 0, out, n_polars, n_warn, msg, msg_len);

    char path[1024];
    if (param_len < (int32_t)sizeof path) {
        memcpy(path, param_str, (size_t)param_len);
        path[param_len] = '\0';
        FILE *f = fopen(path, "rb");
        if (f) {
            if (fseek(f, 0, SEEK_END) != 0) { fclose(f); ua_msg(msg, msg_len, "ua_params_load: seek failed"); return -1; }
            long sz = ftell(f);
            if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); ua_msg(msg, msg_len, "ua_params_load: tell/seek failed"); return -1; }
            char *text = (char *)malloc((size_t)sz + 1);
            if (!text) { fclose(f); ua_msg(msg, msg_len, "ua_params_load: out of memory"); return -1; }
            size_t got = fread(text, 1, (size_t)sz, f);
            fclose(f);
            int rc = ua_params_parse(text, (int32_t)got, out, n_polars, n_warn, msg, msg_len);
            free(text);
            return rc;
        }
    }
    /* not an openable path: parse the string itself as inline parameters */
    return ua_params_parse(param_str, param_len, out, n_polars, n_warn, msg, msg_len);
}

/* ------------------------------------------------------------------ */
/* Per-polar tables (deep copies + derived separation tables)         */
/* ------------------------------------------------------------------ */
typedef struct {
    int32_t n_alpha;
    double *alpha, *Cl, *Cd, *Cm; /* deep copies; Cm may be NULL (no Cm column) */
    double  alpha0;    /* == Fortran BL_p%alpha0 (ABI passthrough, UA_Dll.f90) */
    double  Cl_alpha;  /* == Fortran BL_p%c_lalpha (ABI passthrough) */
    double  Cd0;       /* AirfoilInfo.f90:929-937,972: min(Cd) over |alpha|<=20deg */
    double *f_st;      /* [n_alpha] separation function on the native alpha grid */
    double *cl_fs;     /* [n_alpha] fully-separated coefficient on the native grid */
    /* Cn-based tables (UA_f_cn models: HGMV, HGMV360; NULL for Cl-based) */
    double *cn;        /* [n_alpha] Cn = Cl cos(a) + (Cd - Cd0) sin(a) */
    double *cn_fa;     /* [n_alpha] fully-attached Cn (ComputeUA360_AttachedFlow) */
    double *cn_fs;     /* [n_alpha] fully-separated Cn (ComputeUA360_updateCnSeparated) */
    /* breakpoints derived by the Cn-based builder (mirror of BL_p fields) */
    double alphaLower, alphaUpper;       /* snapped to grid (AttachedFlow overwrite) */
    double c_alphaLower, c_alphaUpper;   /* cn at iLower/iUpper */
    double alphaBreakLower, alphaBreakUpper;
    double CnBreakLower, CnBreakUpper;
    double alpha0ReverseFlow;
    int32_t iLower, iUpper;
    ua_polar_params prm; /* parsed UADLLParamFile record for this polar */
} ua_polar;

/* AirfoilInfo.f90 ComputeUASeparationFunction_onCl, lines 1219-1297 -- the
 * COMPLETE three-stage pipeline. Used by the built-in for UA_HGM and UA_Oye
 * (AirfoilInfo.f90:883: UA_f_cn = UAMod /= UA_HGM .and. UAMod /= UA_Oye):
 *   1. Kirchhoff inversion per row (:1245-1275);
 *   2. ComputeUASeparationFunction_zero (:1315-1360): beyond the f-minima
 *      bracketing [alphaLower, alphaUpper], force f=0, cl_fs=cl, and a
 *      break-line cl_fa; sets alphaBreak/CnBreak. REQUIRES prm.alphaLower/
 *      alphaUpper (from the built-in .UA.sum).
 *   3. "Ensuring everything is in harmony" (:1279-1292): re-derive f from
 *      (cl - fs)/(cl_inv - fs), clipped [0,1].
 * (hgm_dll.c, frozen, implements stage 1 only -- a documented deviation that
 * matters beyond the [alphaLower, alphaUpper] neighborhood, e.g. deep stall.)
 * Returns 0 on success, -1 on allocation failure. */
static inline int ua_build_septables_on_cl(ua_polar *p) {
    int32_t n = p->n_alpha;
    p->f_st  = (double *)malloc(sizeof(double) * (size_t)n);
    p->cl_fs = (double *)malloc(sizeof(double) * (size_t)n);
    double *cl_fa = (double *)malloc(sizeof(double) * (size_t)n);
    if (!p->f_st || !p->cl_fs || !cl_fa) { free(cl_fa); return -1; }

    /* ---- stage 1: Kirchhoff inversion ---- */
    for (int32_t i = 0; i < n; i++) {
        double a  = p->alpha[i];
        double cl = p->Cl[i];
        double f_st, fs;
        if (fabs(p->Cl_alpha) < 1e-12) {
            f_st = 0.0;                     /* AirfoilInfo.f90:1236-1240 */
            fs   = cl;
        } else if (fabs(a - p->alpha0) < 1e-10) {
            f_st = 1.0;                     /* Eq. 59 */
            fs   = cl * 0.5;                /* Eq. 61 */
        } else {
            double cl_ratio = cl / (p->Cl_alpha * (a - p->alpha0));
            if (cl_ratio < 0.0) cl_ratio = 0.0;
            f_st = (2.0 * sqrt(cl_ratio) - 1.0);
            f_st = f_st * f_st;
            if (f_st < 1.0) {
                if (f_st < 0.0) f_st = 0.0;
                fs = (cl - p->Cl_alpha * (a - p->alpha0) * f_st) / (1.0 - f_st); /* Eq. 61 */
            } else {
                f_st = 1.0;
                fs = cl * 0.5;
            }
        }
        p->f_st[i]  = f_st;
        p->cl_fs[i] = fs;
        cl_fa[i]    = p->Cl_alpha * (a - p->alpha0);  /* :1273 */
    }
    if (fabs(p->Cl_alpha) < 1e-12) { free(cl_fa); return 0; } /* :1236 branch keeps stage-1 values */

    /* ---- stage 2: ComputeUASeparationFunction_zero (:1315-1360) ---- */
    {
        /* iTemp: FIRST row of min f among alpha < alphaLower; iLow: LAST row
         * (max alpha) below alphaLower whose f equals that min. iHigh: FIRST
         * row of min f among alpha > alphaUpper. (1-based in Fortran; kept
         * 0-based here with the same selection semantics.) */
        int32_t iTemp = -1, iLow = -1, iHigh = -1;
        for (int32_t i = 0; i < n; i++) {
            if (p->alpha[i] < p->prm.alphaLower &&
                (iTemp < 0 || p->f_st[i] < p->f_st[iTemp])) iTemp = i;
        }
        if (iTemp >= 0) {
            for (int32_t i = 0; i < n; i++)
                if (p->alpha[i] < p->prm.alphaLower && p->f_st[i] == p->f_st[iTemp]) iLow = i;
        }
        for (int32_t i = 0; i < n; i++) {
            if (p->alpha[i] > p->prm.alphaUpper &&
                (iHigh < 0 || p->f_st[i] < p->f_st[iHigh])) iHigh = i;
        }
        if (iLow >= 0 && iHigh >= 0) {
            p->alphaBreakUpper = p->alpha[iHigh];
            p->alphaBreakLower = p->alpha[iLow];
            p->CnBreakUpper    = cl_fa[iHigh];
            p->CnBreakLower    = cl_fa[iLow];
            double c_RateBreak = (p->CnBreakUpper - p->CnBreakLower)
                               / ((p->alphaBreakUpper - UA_TWOPI) - p->alphaBreakLower);
            for (int32_t i = 0; i <= iLow; i++) {
                cl_fa[i]    = (p->alpha[i] - p->alphaBreakLower) * c_RateBreak + p->CnBreakLower;
                p->cl_fs[i] = p->Cl[i];
                p->f_st[i]  = 0.0;
            }
            for (int32_t i = iHigh; i < n; i++) {
                cl_fa[i]    = (p->alpha[i] - p->alphaBreakUpper) * c_RateBreak + p->CnBreakUpper;
                p->cl_fs[i] = p->Cl[i];
                p->f_st[i]  = 0.0;
            }
        }
    }

    /* ---- stage 3: harmony pass (:1279-1292) ---- */
    for (int32_t i = 0; i < n; i++) {
        double fs = p->cl_fs[i];
        double cl_inv = p->Cl_alpha * (p->alpha[i] - p->alpha0);   /* Eq. 64 */
        if (fabs(cl_inv - fs) > 1e-12 * fmax(1.0, fabs(cl_inv))) {
            double f = (p->Cl[i] - fs) / (cl_inv - fs);            /* Eq. 60 */
            p->f_st[i] = ua_clamp(f, 0.0, 1.0);
        } else {
            p->f_st[i] = 1.0;
        }
    }

    free(cl_fa);
    return 0;
}

/* ---- Cn-based separation tables (UA_f_cn true: HGMV, HGMV360) -------- */
/* Ports of AirfoilInfo.f90 Calculate_Cn (:1155-1172), Compute_iLoweriUpper
 * (:1299-1313), ComputeUA360_AttachedFlow (:1362-1459),
 * ComputeUA360_updateSeparationF (:1461-1533),
 * ComputeUA360_updateCnSeparated (:1535-1563), ComputeUA360_CnOffset
 * (:1565-1586), and NWTC_Num.f90 fZeros (:7168-7203).
 * Requires prm.alphaLower/alphaUpper (from the built-in run's .UA.sum);
 * everything else is derived exactly as the built-in does. Cd0 is the value
 * used in the Cn construction (pass 0.0 for HGMV360 per AirfoilInfo.f90:954/968). */

/* ComputeUA360_CnOffset */
static inline double ua_cn_offset360(const ua_polar *p, int32_t row) {
    double CnOffset = (p->cn[p->iLower - 1] > -0.05) ? p->cn[p->iLower - 1] + 0.05 : 0.0;
    double SlopeScale = 0.1 * (180.0 / UA_PI);
    return CnOffset * (tanh(SlopeScale * (p->alpha[row] + UA_PIBY2)) -
                       tanh(SlopeScale * (p->alpha[row] - UA_PIBY2))) / 2.0;
}

/* Returns 0 ok, -1 OOM. Populates cn, cn_fa, f_st, cn_fs + breakpoints. */
static inline int ua_build_septables_on_cn(ua_polar *p, double Cd0_for_cn) {
    int32_t n = p->n_alpha;
    p->cn    = (double *)malloc(sizeof(double) * (size_t)n);
    p->cn_fa = (double *)malloc(sizeof(double) * (size_t)n);
    p->cn_fs = (double *)malloc(sizeof(double) * (size_t)n);
    p->f_st  = (double *)malloc(sizeof(double) * (size_t)n);
    double *tmp_a = (double *)malloc(sizeof(double) * (size_t)n);
    double *tmp_f = (double *)malloc(sizeof(double) * (size_t)n);
    if (!p->cn || !p->cn_fa || !p->cn_fs || !p->f_st || !tmp_a || !tmp_f) {
        free(tmp_a); free(tmp_f);
        return -1;
    }

    /* Calculate_Cn */
    for (int32_t i = 0; i < n; i++)
        p->cn[i] = p->Cl[i] * cos(p->alpha[i]) + (p->Cd[i] - Cd0_for_cn) * sin(p->alpha[i]);

    /* Compute_iLoweriUpper (1-based Fortran -> 0-based; iLower here is the
     * 1-BASED index kept for parity with the Fortran comments; array access
     * subtracts 1) */
    {
        /* Tolerant comparisons: the documented source of prm.alphaLower/Upper
         * is the built-in run's .UA.sum, which reports the POST-SNAP grid
         * values (ComputeUA360_AttachedFlow overwrites UA_BL%alphaLower/Upper
         * with p%alpha(iLower/iUpper)). A strict >= / <= then loses the tie to
         * deg<->rad round-trip noise (~1e-9 rad) and lands one grid point
         * inside. 1e-6 rad is far below any realistic polar spacing. */
        const double snap_eps = 1e-6;
        int32_t iL = 0, iU = 0;
        for (int32_t i = 0; i < n; i++) { if (p->alpha[i] >= p->prm.alphaLower - snap_eps) { iL = i + 1; break; } }
        for (int32_t i = n - 1; i >= 0; i--) { if (p->alpha[i] <= p->prm.alphaUpper + snap_eps) { iU = i + 1; break; } }
        if (iL < 1) iL = 1; if (iL > n - 1) iL = n - 1;
        if (iU < 2) iU = 2; if (iU > n)     iU = n;
        p->iLower = iL; p->iUpper = iU;
    }
    int32_t iL = p->iLower, iU = p->iUpper; /* 1-based */

    /* ComputeUA360_AttachedFlow */
    p->alphaLower   = p->alpha[iL - 1];
    p->alphaUpper   = p->alpha[iU - 1];
    p->c_alphaLower = p->cn[iL - 1];
    p->c_alphaUpper = p->cn[iU - 1];

    double CnSlopeUpper = (p->cn[iU - 2] - p->cn[iU - 1]) / (p->alpha[iU - 2] - p->alpha[iU - 1]);
    double alpha0Upper  = (fabs(CnSlopeUpper) < 1e-30) ? p->alpha[iU - 1]
                          : p->alpha[iU - 1] - p->cn[iU - 1] / CnSlopeUpper;
    double CnSlopeLower = (p->cn[iL - 1] - p->cn[iL]) / (p->alpha[iL - 1] - p->alpha[iL]);
    double alpha0Lower  = (fabs(CnSlopeLower) < 1e-30) ? p->alpha[iL - 1]
                          : p->alpha[iL - 1] - p->cn[iL - 1] / CnSlopeLower;

    /* fZeros(alpha, cn, Period=2pi): piecewise-linear zero crossings */
    p->alpha0ReverseFlow = p->alpha[0]; /* default if no roots */
    {
        double best = -1.0; int found = 0; double root;
        for (int32_t j = 1; j < n; j++) {
            if ((p->cn[j-1] < 0.0 && p->cn[j] >= 0.0) || (p->cn[j-1] >= 0.0 && p->cn[j] < 0.0)) {
                double df = p->cn[j] - p->cn[j-1], dx = p->alpha[j] - p->alpha[j-1];
                root = p->alpha[j] - p->cn[j] * dx / df;
                if (fabs(root) >= 45.0 * UA_D2R && fabs(root) > best) { best = fabs(root); p->alpha0ReverseFlow = root; found = 1; }
            }
        }
        if ((p->cn[n-1] < 0.0 && p->cn[0] >= 0.0) || (p->cn[n-1] >= 0.0 && p->cn[0] < 0.0)) {
            double df = p->cn[0] - p->cn[n-1], dx = p->alpha[0] - p->alpha[n-1] + UA_TWOPI;
            root = p->alpha[0] - p->cn[0] * dx / df;
            if (fabs(root) >= 45.0 * UA_D2R && fabs(root) > best) { p->alpha0ReverseFlow = root; found = 1; }
        }
        if (found && p->alpha0ReverseFlow < -UA_PIBY2) p->alpha0ReverseFlow += UA_TWOPI;
    }
    double CnSlopeReverseFlow = -UA_TWOPI;

    p->alphaBreakUpper = (CnSlopeReverseFlow * p->alpha0ReverseFlow - CnSlopeUpper * alpha0Upper)
                         / (CnSlopeReverseFlow - CnSlopeUpper);
    p->CnBreakUpper    = CnSlopeUpper * (p->alphaBreakUpper - alpha0Upper);
    p->alphaBreakLower = (CnSlopeReverseFlow * (p->alpha0ReverseFlow - UA_TWOPI) - CnSlopeLower * alpha0Lower)
                         / (CnSlopeReverseFlow - CnSlopeLower);
    p->CnBreakLower    = CnSlopeLower * (p->alphaBreakLower - alpha0Lower);

    {
        double x3[3], f3[3];
        x3[0] = p->alpha0ReverseFlow - UA_TWOPI; x3[1] = p->alphaBreakLower; x3[2] = p->alpha[iL - 1];
        f3[0] = 0.0;                             f3[1] = p->CnBreakLower;    f3[2] = p->cn[iL - 1];
        for (int32_t row = 0; row < iL - 1; row++)
            p->cn_fa[row] = ua_interp_extrap(x3, f3, 3, p->alpha[row]);
        for (int32_t row = iL - 1; row < iU; row++)
            p->cn_fa[row] = p->cn[row];
        x3[0] = p->alpha[iU - 1]; x3[1] = p->alphaBreakUpper; x3[2] = p->alpha0ReverseFlow;
        f3[0] = p->cn[iU - 1];    f3[1] = p->CnBreakUpper;    f3[2] = 0.0;
        for (int32_t row = iU; row < n; row++)
            p->cn_fa[row] = ua_interp_extrap(x3, f3, 3, p->alpha[row]);
    }

    /* ComputeUA360_updateSeparationF */
    for (int32_t row = 0; row < n; row++) {
        double offset = ua_cn_offset360(p, row);
        double CnRatio;
        if (fabs(p->cn_fa[row] - offset) < 1e-30) CnRatio = 1.0;
        else CnRatio = (p->cn[row] - offset) / (p->cn_fa[row] - offset);
        if (CnRatio < 0.25) CnRatio = 0.25;
        double f = 2.0 * sqrt(CnRatio) - 1.0;
        f = f * f;
        if (f > 1.0) f = 1.0;
        if (f < 0.0) f = 0.0;
        p->f_st[row] = f;
    }
    for (int32_t row = iL - 1; row < iU; row++) p->f_st[row] = 1.0;

    /* second-peak fix near 180 deg: work on arrays cshifted by iLowerBreak */
    {
        int32_t iLowerBreak = 0; /* 1-based maxloc(alpha, alpha<=alphaBreakLower) */
        for (int32_t i = 0; i < n; i++) if (p->alpha[i] <= p->alphaBreakLower) iLowerBreak = i + 1;
        /* Fortran cshift(v, k): result(i) = v(i+k), wrapping */
        for (int32_t i = 0; i < n; i++) {
            int32_t src = (i + iLowerBreak) % n;
            tmp_a[i] = p->alpha[src];
            tmp_f[i] = p->f_st[src];
        }
        for (int32_t i = 1; i < n; i++)
            if (tmp_a[i] < tmp_a[i-1]) tmp_a[i] += UA_TWOPI;

        int32_t iReverseFlow = 0, iUpperBreak = 0; /* 1-based */
        {
            double fmaxv = -1.0;
            for (int32_t i = 0; i < n; i++)
                if (tmp_a[i] > p->alphaBreakUpper && tmp_f[i] > fmaxv) { fmaxv = tmp_f[i]; iReverseFlow = i + 1; }
            double amin = 0.0; int have = 0;
            for (int32_t i = 0; i < n; i++)
                if (tmp_a[i] >= p->alphaBreakUpper && (!have || tmp_a[i] < amin)) { amin = tmp_a[i]; iUpperBreak = i + 1; have = 1; }
        }
        for (int32_t row = iReverseFlow - 1; row >= iUpperBreak + 1; row--) { /* 1-based loop */
            if (tmp_f[row - 1] == 0.0) tmp_f[row - 2] = 0.0;
            if (tmp_f[row - 2] > tmp_f[row - 1]) tmp_f[row - 1] = 0.5 * (tmp_f[row] + tmp_f[row - 2]);
        }
        for (int32_t row = iReverseFlow + 1; row <= n - 1; row++) { /* 1-based loop */
            if (tmp_f[row - 1] == 0.0) tmp_f[row] = 0.0;
            if (tmp_f[row] > tmp_f[row - 1]) tmp_f[row - 1] = 0.5 * (tmp_f[row] + tmp_f[row - 2]);
        }
        for (int32_t i = 0; i < n; i++) {
            int32_t dst = (i + iLowerBreak) % n; /* undo cshift */
            p->f_st[dst] = tmp_f[i];
        }
    }

    /* ComputeUA360_updateCnSeparated */
    for (int32_t row = 0; row < n; row++) {
        if (fabs(p->f_st[row] - 1.0) < 1e-12) {
            double offset = ua_cn_offset360(p, row);
            p->cn_fs[row] = 0.5 * (p->cn[row] + offset);
        } else {
            p->cn_fs[row] = (p->cn[row] - p->cn_fa[row] * p->f_st[row]) / (1.0 - p->f_st[row]);
        }
    }

    free(tmp_a); free(tmp_f);
    return 0;
}

/* Cn-based table queries (AFI_ComputeAirfoilCoefs equivalents, InterpOrd=1) */
static inline double ua_cnfa_query(const ua_polar *p, double alpha) {
    return ua_interp1(p->alpha, p->cn_fa, p->n_alpha, alpha);
}
static inline double ua_cnfs_query(const ua_polar *p, double alpha) {
    return ua_interp1(p->alpha, p->cn_fs, p->n_alpha, alpha);
}

/* Get_alphaF, Cn-based branch (UnsteadyAero.f90:3073-3098): invert the
 * fully-attached Cn piecewise map at x3. alphaE must be pre-wrapped by the
 * caller if the Fortran wraps it (MPi2Pi at :3074). */
static inline double ua_get_alphaF_cn(const ua_polar *p, double x3, double alphaE) {
    double a2[2], c2[2];
    a2[0] = p->alphaBreakUpper;      c2[0] = p->CnBreakUpper;
    a2[1] = p->alphaBreakLower + UA_TWOPI; c2[1] = p->CnBreakLower;
    if (alphaE < p->alphaBreakLower) {
        return ua_interp_extrap(c2, a2, 2, x3) - UA_TWOPI;   /* note: x is the Cn axis here */
    } else if (alphaE > p->alphaBreakUpper) {
        return ua_interp_extrap(c2, a2, 2, x3);
    } else {
        double aN[4], cN[4];
        aN[0] = p->alphaBreakLower; aN[1] = p->alphaLower;   aN[2] = p->alphaUpper;   aN[3] = p->alphaBreakUpper;
        cN[0] = p->CnBreakLower;    cN[1] = p->c_alphaLower; cN[2] = p->c_alphaUpper; cN[3] = p->CnBreakUpper;
        return ua_interp_extrap(cN, aN, 4, x3);
    }
}

static inline double ua_fst_query(const ua_polar *p, double alpha) {
    double f = ua_interp1(p->alpha, p->f_st, p->n_alpha, alpha);
    return ua_clamp(f, 0.0, 1.0); /* AirfoilInfo.f90:1818 */
}
static inline double ua_clfs_query(const ua_polar *p, double alpha) {
    return ua_interp1(p->alpha, p->cl_fs, p->n_alpha, alpha);
}
static inline double ua_cl_query(const ua_polar *p, double alpha) {
    return ua_interp1(p->alpha, p->Cl, p->n_alpha, alpha);
}
static inline double ua_cd_query(const ua_polar *p, double alpha) {
    return ua_interp1(p->alpha, p->Cd, p->n_alpha, alpha);
}
static inline double ua_cm_query(const ua_polar *p, double alpha) {
    if (!p->Cm) return 0.0; /* AirfoilInfo: no Cm column -> 0 */
    return ua_interp1(p->alpha, p->Cm, p->n_alpha, alpha);
}

/* AirfoilInfo.f90:929-937,972 default Cd0: min(Cd) over |alpha| <= 20 deg */
static inline double ua_compute_default_cd0(const ua_polar *p) {
    int32_t iMin = -1;
    double best = 0.0;
    for (int32_t i = 0; i < p->n_alpha; i++) {
        if (fabs(p->alpha[i]) <= UA_LIMIT_ALPHA_RANGE) {
            if (iMin < 0 || p->Cd[i] < best) { best = p->Cd[i]; iMin = i; }
        }
    }
    if (iMin < 0) {
        for (int32_t i = 0; i < p->n_alpha; i++) {
            if (iMin < 0 || p->Cd[i] < best) { best = p->Cd[i]; iMin = i; }
        }
    }
    return (iMin >= 0) ? best : 0.0;
}

/* Deep-copy the ABI polar tables into ua_polar (separation tables NOT built
 * here -- each model calls its builder). Returns 0 ok, -1 OOM. */
static inline int ua_polar_copy(ua_polar *p, const UA_DllPolar *src) {
    memset(p, 0, sizeof *p);
    p->n_alpha  = src->n_alpha;
    p->alpha    = (double *)malloc(sizeof(double) * (size_t)p->n_alpha);
    p->Cl       = (double *)malloc(sizeof(double) * (size_t)p->n_alpha);
    p->Cd       = (double *)malloc(sizeof(double) * (size_t)p->n_alpha);
    p->Cm       = src->Cm ? (double *)malloc(sizeof(double) * (size_t)p->n_alpha) : NULL;
    if (!p->alpha || !p->Cl || !p->Cd || (src->Cm && !p->Cm)) return -1;
    memcpy(p->alpha, src->alpha, sizeof(double) * (size_t)p->n_alpha);
    memcpy(p->Cl,    src->Cl,    sizeof(double) * (size_t)p->n_alpha);
    memcpy(p->Cd,    src->Cd,    sizeof(double) * (size_t)p->n_alpha);
    if (src->Cm) memcpy(p->Cm, src->Cm, sizeof(double) * (size_t)p->n_alpha);
    p->alpha0   = src->alpha0;
    p->Cl_alpha = src->Cl_alpha;
    p->Cd0      = ua_compute_default_cd0(p);
    return 0;
}

static inline void ua_polar_free(ua_polar *p) {
    free(p->alpha); free(p->Cl); free(p->Cd); free(p->Cm);
    free(p->f_st);  free(p->cl_fs);
    free(p->cn);    free(p->cn_fa); free(p->cn_fs);
    memset(p, 0, sizeof *p);
}

/* ------------------------------------------------------------------ */
/* Kinematics                                                          */
/* ------------------------------------------------------------------ */

/* UnsteadyAero.f90 Get_Alpha34, lines 3109-3117 */
static inline double ua_get_alpha34(double vx, double vy, double omega, double d34_dist) {
    double vx34 = vx + omega * d34_dist;
    return atan2(vx34, vy);
}

/* UnsteadyAero.f90 Get_Tu, lines 3128-3134. Uses max(U, UA_u_min), not
 * max(|U|, ...) -- ported exactly, including asymmetric strongly-negative-U
 * behavior. */
static inline double ua_get_tu(double U, double chord) {
    double tu = chord / (2.0 * fmax(U, UA_U_MIN_C));
    tu = fmin(tu, 50.0);
    tu = fmax(tu, 0.001);
    return tu;
}

/* UnsteadyAero.f90 UA_fixInputs: wrap alpha to (-pi,pi]; if |U| is too small,
 * floor it (sign-preserving) and rebuild v_ac from (alpha,U). */
typedef struct { double U, alpha, vx, vy; } ua_fixed_input;
static inline ua_fixed_input ua_fix_inputs(const UA_DllElemInput *u) {
    ua_fixed_input f;
    f.alpha = ua_wrap_pi(u->alpha34);
    f.U  = u->U;
    f.vx = u->v_ac_x;
    f.vy = u->v_ac_y;
    if (fabs(f.U) < UA_U_MIN_C) {
        f.U = copysign(UA_U_MIN_C, f.U);
        f.vx = sin(f.alpha) * f.U;
        f.vy = cos(f.alpha) * f.U;
    }
    return f;
}

/* ------------------------------------------------------------------ */
/* ABI handshake helpers                                               */
/* ------------------------------------------------------------------ */
static inline int32_t ua_check_info_handshake(const UA_DllInfo *info, char *msg, int32_t msg_len) {
    if (info->abi_version != UA_DLL_ABI_VERSION) {
        if (msg && msg_len > 0)
            snprintf(msg, (size_t)msg_len, "ABI %d != %d", info->abi_version, UA_DLL_ABI_VERSION);
        return -1;
    }
    if (info->struct_size < (int32_t)sizeof(UA_DllInfo)) {
        if (msg && msg_len > 0)
            snprintf(msg, (size_t)msg_len, "ua_dll_getinfo: struct_size %d < %d",
                     info->struct_size, (int32_t)sizeof(UA_DllInfo));
        return -1;
    }
    return UA_DLL_OK;
}

static inline int32_t ua_check_init_handshake(const UA_DllInitInput *init, char *msg, int32_t msg_len) {
    if (init->abi_version != UA_DLL_ABI_VERSION) {
        if (msg && msg_len > 0)
            snprintf(msg, (size_t)msg_len, "ua_dll_init: ABI %d != %d", init->abi_version, UA_DLL_ABI_VERSION);
        return -1;
    }
    if (init->struct_size < (int32_t)sizeof(UA_DllInitInput)) {
        if (msg && msg_len > 0)
            snprintf(msg, (size_t)msg_len, "ua_dll_init: struct_size %d < %d",
                     init->struct_size, (int32_t)sizeof(UA_DllInitInput));
        return -1;
    }
    return UA_DLL_OK;
}

#endif /* UA_DLL_COMMON_H */
