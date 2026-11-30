#include "Methods/Solutes/SoluteHKFgems.h"
#include "Common/Exception.h"
#include <ThermoFun/Common/ThermoProperties.h>
#include <ThermoFun/Common/Constants.h>


namespace ThermoFun {

auto thermoPropertiesAqSoluteHKFgems(real TC, real Pbar, const HKFInputs& subst, const ElectroPropertiesSubstance& aes, const ElectroPropertiesSolventAD& wes, const PropertiesSolventAD&wp, HKFBornTerms* born) -> ThermoPropertiesSubstanceAD
{
    // Get the HKF thermodynamic data of the species
    const auto& hkf = subst.parameters;
    const auto& constants = subst.constants;
    const double ZPrTr = constants.Zr, YPrTr = constants.Yr, Pref = constants.Pr, Tref = constants.Tr, theta = constants.theta, psi = constants.psi;
    (void)ZPrTr; (void)YPrTr; (void)Pref; (void)Tref;

    auto TK = TC + C_to_K;

    if (hkf.size() == 0)
    {
        Exception exception;
        exception.error << "Error in HKFgems EOS";
        exception.reason << "The HKF paramteres for "<< subst.symbol << " are not defined or are not correclty initialized.";
        exception.line = __LINE__;
        RaiseError(exception)
    }
//    if (hkf[0] == 0.0 || hkf[1] == 0.0 || hkf[2] == 0.0)
//    {
//        Exception exception;
//        exception.error << "Error in HKFgems EOS";
//        exception.reason << "The HKF paramteres for "<< subst.symbol << " are not defined or are not correclty initialized.";
//        exception.line = __LINE__;
//        RaiseError(exception);
//    }

//    auto Pbar = P * 1e-05; // Pa to bar

    // Auxiliary variables
//    const auto Pbar = P * 1.0e-05;
//    const auto Tr   = referenceTemperature;
//    const auto Pr   = referencePressure;
//    const auto Zr   = referenceBornZ;
//    const auto Yr   = referenceBornY;
    const auto Gf   = subst.G / cal_to_J;
    const auto Hf   = subst.H / cal_to_J;
    const auto Sr   = subst.S / cal_to_J;
    const auto a1   = hkf[0];
    const auto a2   = hkf[1];
    const auto a3   = hkf[2];
    const auto a4   = hkf[3];
    const auto c1   = hkf[4];
    const auto c2   = hkf[5];
    const auto wr   = hkf[6];
    const auto W    = aes.w;
    const auto dwdT   = aes.wT;
    const auto dwdP   = aes.wP*1e05; // from 1/Pa to 1/bar
    const auto d2wdT2 = aes.wTT;
    const auto Z    = wes.bornZ;
    const auto Y    = wes.bornY;
    const auto Q    = wes.bornQ*1e05; // from 1/Pa to 1/bar
    const auto X    = wes.bornX;

    auto VQterm = 0.4184004e2 * (-W * Q + (-Z - 1.0) * dwdP);

    // the leading constant converts cal/(mol*bar) -> cm3/mol

    auto V   = 0.4184004e2 * (a1 + a2 / (psi + Pbar) + a3 /
                            ( TK - theta) + a4 / (psi + Pbar) / (TK - theta)) + VQterm;

    auto SYterm = W * Y - (-Z - 1.0) * dwdT - wr * YPrTr;
    auto S = Sr + c1 * log(TK / Tref) - c2 / theta
                * (1.0 / (TK - theta) - 1.0 / (Tref - theta) + (1.0 / theta)
                * log(Tref * (TK - theta) / TK / (Tref - theta))) + (a3
                * (Pbar - Pref) + a4 * log((psi + Pbar) / (psi+Pref)))
                * pow((1.0 / (TK-theta)),2.) + SYterm;

    auto CpXtrm = W * TK * X + 2.0 * TK * Y * dwdT + TK * (Z + 1.0) * d2wdT2;
    auto Cp = c1 + c2 / pow((TK - theta),2.) - (2.0 * TK
                / pow((TK-theta),3.)) * (a3 * (Pbar - Pref) + a4
                * log((psi + Pbar) / (psi + Pref))) + CpXtrm;

    auto HYterm = W * (-Z - 1.0) + W * TK * Y - TK * (-Z - 1.0) *dwdT
                - wr * (-ZPrTr - 1.0) - wr * Tref * YPrTr;
    auto H = Hf + c1 * (TK - Tref) - c2 * (1.0
                / (TK - theta) - 1.0 / (Tref - theta)) + a1 * (Pbar
                - Pref) + a2 * log((psi + Pbar) / (psi + Pref))
                + (a3 * (Pbar - Pref) + a4 * log((psi + Pbar)
                / (psi + Pref))) * ((2.0 * TK - theta) / pow((TK - theta),2.))
                + HYterm;

    auto GZterm = W * (-Z - 1.0e0) - wr * (-ZPrTr - 1.0e0) + wr
                 * YPrTr * (TK - Tref);
    auto G = Gf - Sr * (TK - Tref) - c1 * (TK * log(TK
                / Tref) - TK + Tref) + a1 * (Pbar - Pref) + a2
                * log((psi + Pbar) / (psi + Pref)) - c2 * ((1.0 / (TK - theta)
                - 1.0 / (Tref - theta)) * ((theta - TK) / theta) - TK / pow(theta,2.)
                * log((Tref * (TK - theta)) / (TK * (Tref - theta)))) + (1.0
                / (TK - theta)) * (a3 * (Pbar - Pref) + a4 * log((psi + Pbar)
                / (psi + Pref))) + GZterm;
    // GZterm = W * (-Z - 1.0e0);


    // Convert the thermodynamic properties of the gas to the standard units
    V  *= 1e-01; // J/bar
    G  *= cal_to_J;
    H  *= cal_to_J;
    S  *= cal_to_J;
    Cp *= cal_to_J;
    if (born)
        *born = HKFBornTerms{GZterm*cal_to_J, HYterm*cal_to_J, SYterm*cal_to_J, CpXtrm*cal_to_J, VQterm*1e-01};

    ThermoPropertiesSubstanceAD tps;
    tps.volume           = V;
    tps.gibbs_energy     = G;
    tps.enthalpy         = H;
    tps.entropy          = S;
    tps.internal_energy  = tps.enthalpy - Pbar*tps.volume;           // V in J/bar (the term P V was in the wrong units before)
    tps.helmholtz_energy = tps.internal_energy - TK*tps.entropy;
    tps.heat_capacity_cp = Cp;
    tps.heat_capacity_cv = tps.heat_capacity_cp; // approximate Cp = Cv for an aqueous solution

///    aW.twp->gfun = g;  // solvent g-function - passed for b_gamma=f(T,P) 07.06.05

    return tps;
}

//-------------------------------------------------------------------------
// gShok2- Calc  g, dgdP, dgdT, d2gdT2 use equations in Shock et al. (1991)
// units:  T (C), D (g/cm3), beta, dgdP (bars-1)
// alpha, dgdT (K-1), daldT, d2gdT2 (K-2)
auto gShok2(real TC, real Pbar, const PropertiesSolventAD&ps, const HKFModelParameters& constants) -> FunctionG
{
    real a, b, dgdD, /*dgdD2,*/ dadT, dadTT, dbdT, dbdTT, dDdT, dDdP,
                dDdTT, Db, dDbdT, dDbdTT, ft, dftdT, dftdTT, fp, dfpdP,
                f, dfdP, dfdT, d2fdT2, tempy;

//    auto TdegC = T -273.15; // K to C
//    auto Pbar = P * 1e-05; // Pa in bar

//    // Check if the point (T,P) is inside region III or the shaded region in Fig. 6 of
//    // Shock and others (1992), on page 809. In this case, we assume the g function to be zero.
//    if(ps.density > 1000.0 || ps.density < 350.0)
//        return funcG;

    const double C[6]  = {constants.ag1, constants.ag2, constants.ag3, constants.bg1, constants.bg2, constants.bg3};
    const double cC[3] = {constants.af1, constants.af2, constants.af3};

    // Below the density range of HKF (SUPCRT92 refuses it), g is held at its value at the lowest density of the range,
    // a function of T only (owner, 2026-11-17). Without this, g goes to a (about -2 A) as the density goes to 0, the
    // effective radius of an ion goes to 0 or below, and its G to +-1e8 kJ/mol.
    const double Dmin   = 0.35;  // g/cm3: the lower limit of HKF in SUPCRT92 (Shock et al. 1992)
    const bool held     = ps.density.val() < Dmin * 1000;
    const real D        = held ? real(Dmin) : real(ps.density / 1000); // in g/cm3
    const real beta     = held ? real(0.0) : real(ps.Beta);
    const real alpha    = held ? real(0.0) : real(ps.Alpha);
    const real daldT    = held ? real(0.0) : real(ps.dAldT);

    FunctionG g; 

    if (D.val() >= constants.Dmax)
    {
        thfun_logger->warn(" {} {}: water density higher than 1.4 g*cm-3, Dw = {} g*cm-3. Outside the applicability limits of the HKF model.",
                           __FILE__, __LINE__, ps.density.val()/1000 );
    }

    g.g   = 0.0;
    g.gT  = 0.0;
    g.gP  = 0.0;
    g.gTT = 0.0;
    //    g.gTP = 0.0;
    //    g.gPP = 0.0;

    // Check if the point (T,P) is inside region III or the shaded region in Fig. 6 of
    // Shock and others (1992), on page 809. In this case, we assume the g function to be zero.
    // this is not done in GEMS therefore is commented out here
//    if(ps.density > 1000.0 || ps.density < 350.0)
//        return g;

    const real pw = fabs(1.0e0 - D); // insert Sveta 19/02/2000 (keeps the derivatives of the density)

    a = C[0] + C[1]*TC + C[2]*pow(TC,2.);
    b = C[3] + C[4]*TC + C[5]*pow(TC,2.);
    g.g = a * pow(pw, b);

    dgdD = - a*b*pow(pw,(b - 1.0e0));
    // dgdD2 = a * b * (b - 1.0e0) * pow((1.0e0 - D),(b - 2.0e0));

    dadT = C[1] + 2.0*C[2]*TC;
    dadTT = 2.0*C[2];
    dbdT = C[4] + 2.0*C[5]*TC;
    dbdTT = 2.0*C[5];

    dDdT = - D * alpha;
    dDdP = D * beta;
    dDdTT = - D * (daldT - pow(alpha,2.));
        // Db = pow((1.0 - D),b);  Fixed by DAK 01.11.00
    Db = pow( pw , b );
    dDbdT = -b * pow(pw,(b - 1.0)) * dDdT + log(pw) * Db  * dbdT;


    dDbdTT = -(b * pow(pw,(b-1.0)) * dDdTT + pow(pw,(b - 1.0)) * dDdT * dbdT
                + b * dDdT * ( -(b - 1.0) * pow(pw,(b - 2.0)) * dDdT
                + log(pw) * pow(pw,(b - 1.0)) * dbdT))
                + log(pw) * pow(pw,b) * dbdTT
                - pow(pw,b) * dbdT * dDdT / (1.0 - D)
                + log(pw) * dbdT * dDbdT;

    g.gP = dgdD * dDdP; // from bar to Pa not necessary!!
    g.gT = a * dDbdT + Db * dadT;
    g.gTT = a * dDbdTT + 2.0e0 * dDbdT * dadT + Db * dadTT;

    // Region II of Shock and others (1992), Fig. 6 on page 809: 155-355 C and P <= 1000 bar, where the difference function f
    // was fitted; the rule of SUPCRT92 (and of this code before 2017). Outside it f is not used: g jumps at 355 C below
    // 1000 bar (by -0.008 A at 300 bar), but f grows as ((T - 155)/300)^16 and gives g of +5 to +800 A at 500-600 C.
    // Open at 155 C and 1000 bar, where f and its derivatives are 0 (the derivatives divide by T - 155 and 1000 - P).
    // With Tfmax above 355 C, f fades out between 355 C and Tfmax instead of stopping at 355 C (hkfFadeWeight).
    real w, wT, wTT;
    hkfFadeWeight(TC, constants.Tfmax, w, wT, wTT);
    if (TC > 155.0 && Pbar < 1000.0 && w > 0.0)
    {
        tempy = ((TC - 155.0) / 300.0);
        ft = pow(tempy,4.8) + cC[0] * pow(tempy,16.);
        dftdT = 4.8e0 / 300.0 * pow(tempy,3.8) + 16.0 / 300.0 * cC[0] * pow(tempy,15.);
        dftdTT = 3.8 * 4.8 / (300.0 * 300.0) * pow(tempy,2.8)
                 + 15.0 * 16.0 / (300.0 * 300.0) * cC[0] * pow(tempy,14.);
        fp = cC[1] * pow((1000.0 - Pbar),3.) + cC[2] * pow((1000.0 - Pbar),4.);
        dfpdP  = -3.0 * cC[1] * pow((1000.0 - Pbar),2.) - 4.0 * cC[2] * pow((1000.0 - Pbar),3.);

        f = ft * fp;
        dfdP = ft * dfpdP;
        dfdT = fp * dftdT;
        d2fdT2 = fp * dftdTT;

        g.g -= w * f;
        g.gP -= w * dfdP/1e05; // from bar to Pa
        g.gT -= w * dfdT + wT * f;
        g.gTT -= w * d2fdT2 + 2.0 * wT * dfdT + wTT * f;
    }

    return g;
}

auto omeg92(FunctionG g, const HKFInputs& species) -> ElectroPropertiesSubstance
{
    const double eta = species.constants.eta, gref = species.constants.gr, zeta = species.constants.zeta;
    real reref, re, Z3, Z4;
    const auto chg = species.charge;

    const auto& hkf = species.parameters;
    const auto wref = hkf[6] /*hkf.wref*/;

    ElectroPropertiesSubstance eps;
    eps.w   = 0.0;
    eps.wP  = 0.0;
    eps.wT  = 0.0;
    eps.wTT = 0.0;

    if( chg == 0.0 )  // neutral aqueous species
    {
        eps.w   = wref;
    }
    else  // charged aqueous species
    {
        reref = pow(chg,2.) / (wref / eta + chg / (zeta + gref));
        re = reref + fabs(chg) * g.g;
        eps.reref = reref;
        eps.re = re;
        eps.w = eta * (pow(chg,2.) / re - chg / (zeta + g.g));
        Z3 = fabs(pow(chg,3.)) / pow(re,2.) - chg / pow((zeta + g.g),2.);
        Z4 = fabs(pow(chg,4.)) / pow(re,3.) - chg / pow((zeta + g.g),3.);
        eps.wP  = -eta * Z3 * g.gP;
        eps.wT  = -eta * Z3 * g.gT;
        eps.wTT = 2.0 * eta * Z4 * pow(g.gT,2.) - eta * Z3 * g.gTT;
    }
    return eps;
}

}
