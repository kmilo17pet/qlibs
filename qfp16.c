/*!
 * @file qfp16.c
 * @author J. Camilo Gomez C.
 * @note This file is part of the qLibs distribution.
 **/

#include "qfp16.h"
#include <ctype.h>
#include <stdbool.h>

/*used only for internal operations*/
/*! @cond  */
struct _qFP16_intern_s //skipcq: CXX-E2000
{
    const qFP16_t
    exp_max,
    f_6_5;                  /* [ 6.5 ] */
    const float one_fp16_f; /* [ 1/65536 ] */
    const double one_fp16_d;/* [ 1/65536 ] */
    const uint32_t
    overflow_mask,
    fraction_mask,
    integer_mask;
};

static const struct _qFP16_intern_s intern = { //skipcq: CXX-E2000
    /*exp_max*/         681391,
    /*f_6_5*/           425984,
    /*one_fp16_f*/      0.0000152587890625F,
    /*one_fp16_d*/      0.0000152587890625,
    /*overflow_mask*/   0x80000000U,
    /*fraction_mask*/   0x0000FFFFU,
    /*integer_mask*/    0xFFFF0000U
};

const struct _qFP16_const_s qFP16 = { //skipcq: CXX-E2000
    /*f_e*/             178145,
    /*f_log2e*/         94548,
    /*f_log10e*/        28462,
    /*f_ln2*/           45426,
    /*f_ln10*/          150902,
    /*f_pi*/            205887,
    /*f_pi_2*/          102944,
    /*f_2pi*/           411775,
    /*f_pi_4*/          51471,
    /*f_1_pi*/          20861,
    /*f_2_pi*/          41722,
    /*f_2_sqrtpi*/      73949,
    /*f_sqrt2*/         92682,
    /*f_sqrt1_2*/       46341,
    /*epsilon*/         1,
    /*max*/             2147483647,
    /*overflow*/        -2147483648,
    /*one*/             65536,
    /*one_half*/        32768,
    /*f_180_pi*/        3754936,
    /*f_pi_180*/        1144,
    /*f_180*/           11796480,
    /*f_360*/           23592960,
};

static qFP16_Settings_t fp_default = { -2147483647, 2147483647, 1U, 0U }; //skipcq: CXX-W2009
static qFP16_Settings_t *fp = &fp_default; //skipcq: CXX-W2009

/*! @endcond  */

static uint32_t qFP16_clz32( uint32_t x );
static int64_t qFP16_log_mantissa_q31( const uint32_t m );
static qFP16_t qFP16_q31_to_fp( const int64_t val );
static char *qFP16_itoa( char *buf,
                         uint32_t scale,
                         uint32_t value,
                         uint8_t skip );
static qFP16_t qFP16_Saturate( const qFP16_t nsInput,
                               const qFP16_t x,
                               const qFP16_t y );

/*cstat -MISRAC2012-Rule-10.8 -CERT-FLP34-C -MISRAC2012-Rule-1.3_n -MISRAC2012-Rule-10.1_R6 -ATH-shift-neg -CERT-INT34-C_c*/

/*============================================================================*/
int qFP16_SettingsSet( qFP16_Settings_t * const instance,
                       qFP16_t min,
                       qFP16_t max,
                       uint8_t rounding,
                       uint8_t saturate )
{
    int retValue = 0;

    if ( ( NULL != instance ) && ( max > min ) && ( rounding <= 1U ) && ( saturate <= 1U ) ) {
        instance->min = min;
        instance->max = max;
        instance->rounding = rounding;
        instance->saturate = saturate;
        retValue = 1;
    }
    else {
        (void)fp_default;
    }

    return retValue;
}
/*============================================================================*/
void qFP16_SettingsSelect( qFP16_Settings_t * const instance )
{
    if ( NULL == instance ) {
        fp = &fp_default;
    }
    else {
        fp = instance;
    }
}
/*============================================================================*/
int qFP16_FPToInt( const qFP16_t x )
{
    int retValue;

    if ( 1U == fp->rounding ) {
        if ( x >= 0 ) {
            /*cppcheck-suppress misra-c2012-10.1 */
            retValue = ( x + ( qFP16.one >> 1 ) ) / qFP16.one;
        }
        else {
            /*cppcheck-suppress misra-c2012-10.1 */
            retValue = ( x - ( qFP16.one >> 1 ) ) / qFP16.one;
        }
    }
    else {
        retValue = (int)( (uint32_t)x >> 16 );
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_IntToFP( const int x )
{
    return (qFP16_t)( (uint32_t)x << 16 );
}
/*============================================================================*/
qFP16_t qFP16_FloatToFP( const float x )
{
    float retValue;
    /*cstat -CERT-FLP36-C*/
    retValue = x * (float)qFP16.one;
    /*cstat +CERT-FLP36-C*/
    if ( 1U == fp->rounding ) {
        retValue += ( retValue >= 0.0F ) ? 0.5F : -0.5F;
    }

    return (qFP16_t)retValue;
}
/*============================================================================*/
float qFP16_FPToFloat( const qFP16_t x )
{
    /*cstat -CERT-FLP36-C*/
    return (float)x * intern.one_fp16_f;
    /*cstat +CERT-FLP36-C*/
}
/*============================================================================*/
qFP16_t qFP16_DoubleToFP( const double x )
{
    double retValue;
    /*cstat -CERT-FLP36-C*/
    retValue = x * (double)qFP16.one;
    /*cstat +CERT-FLP36-C*/
    if ( 1U == fp->rounding ) {
        retValue += ( retValue >= 0.0 ) ? 0.5 : -0.5;
    }

    return (qFP16_t)retValue;
}
/*============================================================================*/
double qFP16_FPToDouble( const qFP16_t x )
{
    /*cstat -CERT-FLP36-C*/
    return (double)x * intern.one_fp16_d;
    /*cstat +CERT-FLP36-C*/
}
/*============================================================================*/
qFP16_t qFP16_Abs( const qFP16_t x )
{
    qFP16_t retValue;

    if ( x == fp->min ) {
        retValue = qFP16.overflow;
    }
    else {
        retValue = ( x >= 0 ) ? x : -x;
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_Floor( const qFP16_t x )
{
    /*cppcheck-suppress misra-c2012-10.8 */
    return (qFP16_t)( (uint32_t)x & intern.integer_mask );
}
/*============================================================================*/
qFP16_t qFP16_Ceil( const qFP16_t x )
{
    /*cstat -MISRAC2012-Rule-10.1_R2*/
    return ( x & (qFP16_t)intern.integer_mask ) +
           ( ( x & (qFP16_t)intern.fraction_mask ) ? qFP16.one : 0 );
    /*cstat +MISRAC2012-Rule-10.1_R2*/
}
/*============================================================================*/
qFP16_t qFP16_Round( const qFP16_t x )
{
    return qFP16_Floor( x + qFP16.one_half );
}
/*============================================================================*/
qFP16_t qFP16_Add( const qFP16_t X,
                   const qFP16_t Y )
{
    uint32_t x = (uint32_t)X, y = (uint32_t)Y;
    uint32_t retValue;

    retValue =  x + y;
    if ( ( 0U == ( ( x ^ y ) & intern.overflow_mask ) ) && ( 0U != ( ( x ^ retValue ) & intern.overflow_mask ) ) ) {
        retValue = (uint32_t)qFP16.overflow;
    }

    return qFP16_Saturate( (qFP16_t)retValue, X, X );
}
/*============================================================================*/
qFP16_t qFP16_Sub( const qFP16_t X,
                   const qFP16_t Y )
{
    uint32_t x = (uint32_t)X, y = (uint32_t)Y;
    uint32_t retValue;

    retValue =  x - y;
    if ( ( 0U != ( ( x ^ y ) & intern.overflow_mask ) ) && ( 0U != ( ( x ^ retValue ) & intern.overflow_mask ) ) ) {
        retValue = (uint32_t)qFP16.overflow;
    }

    return qFP16_Saturate( (qFP16_t)retValue, X, X );
}
/*============================================================================*/
qFP16_t qFP16_Mul( const qFP16_t x,
                   const qFP16_t y )
{
    qFP16_t retValue = qFP16.overflow;
    int64_t product = (int64_t)x * (int64_t)y;
    int64_t shifted;

    if ( 1U == fp->rounding ) {
        product += ( product >= 0 ) ? (int64_t)0x8000 : (int64_t)0x7FFF;
    }
    /*cppcheck-suppress misra-c2012-10.1 */
    shifted = product >> 16;
    if ( ( shifted > (int64_t)qFP16.overflow ) && ( shifted <= (int64_t)qFP16.max ) ) {
        retValue = (qFP16_t)shifted;
    }

    return qFP16_Saturate( retValue, x, y );
}
/*============================================================================*/
qFP16_t qFP16_Div( const qFP16_t x,
                   const qFP16_t y )
{
    qFP16_t retValue = fp->min;

    if ( 0 != y ) {
        uint32_t ux = ( x >= 0 ) ? (uint32_t)x : ( 0U - (uint32_t)x );
        uint32_t uy = ( y >= 0 ) ? (uint32_t)y : ( 0U - (uint32_t)y );

        retValue = qFP16.overflow;
        if ( (uint64_t)ux < ( (uint64_t)uy << 15U ) ) {
            uint64_t num = (uint64_t)ux << 16U;
            uint64_t q = num / (uint64_t)uy;

            if ( 1U == fp->rounding ) {
                uint64_t rem = num - ( q * (uint64_t)uy );
                if ( ( rem << 1U ) >= (uint64_t)uy ) {
                    ++q;
                }
            }
            if ( q < 0x80000000ULL ) {
                retValue = (qFP16_t)q;
                /*cppcheck-suppress misra-c2012-10.8 */
                if ( 0U != ( ( (uint32_t)x ^ (uint32_t)y ) & intern.overflow_mask ) ) {
                    if ( (uint32_t)q == (uint32_t)fp->min ) {
                        retValue = qFP16.overflow;
                    }
                    else {
                        retValue = -retValue;
                    }
                }
            }
        }
    }

    return qFP16_Saturate( retValue, x, y );
}
/*============================================================================*/
qFP16_t qFP16_Mod( const qFP16_t x,
                   const qFP16_t y )
{
    qFP16_t retValue = 0;

    if ( 0 != y ) {
      retValue = x % y;
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_Sqrt( qFP16_t x )
{
    static const uint16_t rsqrt_lut[ 48 ] = {
        32268U, 31332U, 30474U, 29682U, 28949U, 28268U, 27632U, 27038U,
        26481U, 25956U, 25462U, 24994U, 24552U, 24132U, 23733U, 23354U,
        22992U, 22646U, 22315U, 21999U, 21695U, 21404U, 21124U, 20855U,
        20596U, 20346U, 20106U, 19873U, 19649U, 19431U, 19221U, 19018U,
        18821U, 18630U, 18444U, 18264U, 18090U, 17920U, 17755U, 17594U,
        17438U, 17285U, 17137U, 16992U, 16851U, 16714U, 16579U, 16448U
    };
    qFP16_t retValue = qFP16.overflow;

    if ( 0 == x ) {
        retValue = 0;
    }
    else if ( x > 0 ) {
        uint32_t ux = (uint32_t)x;
        uint32_t lz = qFP16_clz32( ux );
        uint32_t s = lz >> 1U;
        uint32_t m = ux << ( s << 1U );
        uint32_t idx = ( m >> 26U ) - 16U;
        uint64_t y = (uint64_t)rsqrt_lut[ idx ] << 16U;
        uint64_t y2, my2, r, n;

        /* Two Newton-Raphson iterations for 1/sqrt(m) in Q30 */
        y2 = ( y * y ) >> 30U;
        my2 = ( (uint64_t)m * y2 ) >> 32U;
        y = ( y * ( 0xC0000000ULL - my2 ) ) >> 31U;

        y2 = ( y * y ) >> 30U;
        my2 = ( (uint64_t)m * y2 ) >> 32U;
        y = ( y * ( 0xC0000000ULL - my2 ) ) >> 31U;

        r = ( ( (uint64_t)m * y ) + ( 1ULL << ( 37U + s ) ) ) >> ( 38U + s );
        n = (uint64_t)ux << 16U;

        while ( ( ( r + 1ULL ) * ( r + 1ULL ) ) <= n ) {
            ++r;
        }
        while ( ( r * r ) > n ) {
            --r;
        }
        if ( ( 1U == fp->rounding ) && ( ( n - ( r * r ) ) > r ) ) {
            ++r;
        }
        retValue = (qFP16_t)r;
    }
    else {
        /* negative input: retValue remains qFP16.overflow */
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_Exp( qFP16_t x )
{
    qFP16_t retValue;

    if ( 0 == x ) {
        retValue = qFP16.one;
    }
    else if ( x == qFP16.one ) {
        retValue = qFP16.f_e;
    }
    else if ( x >= intern.exp_max ) {
        retValue = fp->max;
    }
    else if ( x <= -intern.exp_max ) {
        retValue = 0;
    }
    else {
        /* Range reduction: x = k * ln(2) + r, |r| <= ln(2)/2 in Q32 */
        /*cppcheck-suppress misra-c2012-10.1 */
        int32_t k = (int32_t)( ( ( (int64_t)x * (int64_t)94548 ) + 0x80000000LL ) >> 32 );
        /*cppcheck-suppress misra-c2012-10.1 */
        int64_t r = ( ( (int64_t)x * 16777216LL ) - ( (int64_t)k * 762123384786LL ) + 128LL ) >> 8;
        int64_t p;
        uint64_t y;
        uint32_t shift;

        /* Degree-8 Taylor polynomial for exp(r) in Q32 */
        p = 106522LL;                                    /* 1/8! */
        p = 852176LL     + ( ( p * r ) >> 32 );          /* 1/7! */
        p = 5965232LL    + ( ( p * r ) >> 32 );          /* 1/6! */
        p = 35791394LL   + ( ( p * r ) >> 32 );          /* 1/5! */
        p = 178956971LL  + ( ( p * r ) >> 32 );          /* 1/4! */
        p = 715827883LL  + ( ( p * r ) >> 32 );          /* 1/3! */
        p = 2147483648LL + ( ( p * r ) >> 32 );          /* 1/2! */
        p = 4294967296LL + ( ( p * r ) >> 32 );          /* 1/1! */
        y = (uint64_t)( 4294967296LL + ( ( p * r ) >> 32 ) );

        shift = (uint32_t)( 16 - k );
        if ( 1U == fp->rounding ) {
            y += 1ULL << ( shift - 1U );
        }
        retValue = (qFP16_t)( y >> shift );
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_Log( qFP16_t x )
{
    qFP16_t retValue = qFP16.overflow;

    if ( x > 0 ) {
        uint32_t ux = (uint32_t)x;
        uint32_t lz = qFP16_clz32( ux );
        int32_t e = 15 - (int32_t)lz;
        int64_t ln_m = qFP16_log_mantissa_q31( ux << lz );
        int64_t val = ( (int64_t)e * 1488522236LL ) + ln_m;

        retValue = qFP16_q31_to_fp( val );
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_Log2( const qFP16_t x )
{
    qFP16_t retValue = qFP16.overflow;

    if ( x > 0 ) {
        uint32_t ux = (uint32_t)x;
        uint32_t lz = qFP16_clz32( ux );
        int32_t e = 15 - (int32_t)lz;
        int64_t ln_m = qFP16_log_mantissa_q31( ux << lz );
        /*cppcheck-suppress misra-c2012-10.1 */
        int64_t log2_m = ( ln_m * 3098164009LL ) >> 31;
        int64_t val = ( (int64_t)e * 2147483648LL ) + log2_m;

        retValue = qFP16_q31_to_fp( val );
    }
    if ( 1U == fp->saturate ) {
        if ( qFP16.overflow == retValue ) {
            retValue = fp->min;
        }
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_RadToDeg( const qFP16_t x )
{
    return qFP16_Mul( qFP16_WrapToPi( x ), qFP16.f_180_pi );
}
/*============================================================================*/
qFP16_t qFP16_DegToRad( qFP16_t x )
{
    return qFP16_Mul( qFP16_WrapTo180( x ), qFP16.f_pi_180 );
}
/*============================================================================*/
qFP16_t qFP16_WrapToPi( qFP16_t x )
{
    if ( ( x < -qFP16.f_pi ) || ( x > qFP16.f_pi ) ) {
        while ( x > qFP16.f_pi ) {
            x -= qFP16.f_2pi;
        }
        while ( x <= -qFP16.f_pi ) {
            x += qFP16.f_2pi;
        }
    }

    return x;
}
/*============================================================================*/
qFP16_t qFP16_WrapTo180( qFP16_t x )
{
    if ( ( x < -qFP16.f_180 ) || ( x > qFP16.f_180 ) ) {
        while ( x > qFP16.f_180 ) {
            x -= qFP16.f_360;
        }
        while ( x <= -qFP16.f_180 ) {
            x += qFP16.f_360;
        }
    }

    return x;
}
/*============================================================================*/
qFP16_t qFP16_Sin( qFP16_t x )
{
    qFP16_t retValue, x2;

    x = qFP16_WrapToPi( x );
    x2 = qFP16_Mul( x ,x );
    retValue = x;
    x = qFP16_Mul( x, x2 );
    retValue -= ( x / 6 ); /*x^3/3!*/
    x = qFP16_Mul( x, x2 );
    retValue += ( x / 120 ); /*x^5/5!*/
    x = qFP16_Mul( x, x2 );
    retValue -= ( x / 5040 ); /*x^7/7!*/
    x = qFP16_Mul( x, x2 );
    retValue += ( x / 362880 ); /*x^9/9!*/
    x = qFP16_Mul( x, x2);
    retValue -= ( x / 39916800 ); /*x^11/11!*/

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_Cos( qFP16_t x )
{
    return qFP16_Sin( x + qFP16.f_pi_2 );
}
/*============================================================================*/
qFP16_t qFP16_Tan( qFP16_t x )
{
    qFP16_t a ,b;

    a = qFP16_Sin( x );
    b = qFP16_Cos( x );

    return qFP16_Div( a, b );
}
/*============================================================================*/
qFP16_t qFP16_Atan2( const qFP16_t y,
                     const qFP16_t x )
{
    qFP16_t absY, mask, angle, r, r_3;
    const qFP16_t QFP16_0_981689 = 0x0000FB50;
    const qFP16_t QFP16_0_196289 = 0x00003240;
    static const qFP16_t f_3pi_div_4 = 154415; /*3*pi/4*/
    /*cppcheck-suppress misra-c2012-10.1 */
    mask = ( y >> ( sizeof(qFP16_t)*7U ) );
    absY = ( y + mask ) ^ mask;
    if ( x >= 0 ) {
        r = qFP16_Div( ( x - absY ), ( x + absY ) );
        angle = qFP16.f_pi_4;
    }
    else {
        r = qFP16_Div( ( x + absY ), ( absY - x ) );
        angle = f_3pi_div_4;
    }
    r_3 = qFP16_Mul( qFP16_Mul( r, r ), r );
    /* 3rd order polynomial approximation*/
    angle += qFP16_Mul( QFP16_0_196289, r_3 ) - qFP16_Mul( QFP16_0_981689, r );
    /*cstat -ATH-neg-check-nonneg*/
    if ( y < 0 ) { /*ATH-neg-check-nonneg false positive*/
        angle = -angle;
    }
    /*cstat +ATH-neg-check-nonneg*/
    return angle;
}
/*============================================================================*/
qFP16_t qFP16_Atan( qFP16_t x )
{
    return qFP16_Atan2( x, qFP16.one );
}
/*============================================================================*/
qFP16_t qFP16_Asin( qFP16_t x )
{
    qFP16_t retValue = 0;

    if ( ( x <= qFP16.one ) && ( x >= -qFP16.one ) ) {
        retValue = qFP16.one - qFP16_Mul( x, x );
        retValue = qFP16_Div( x, qFP16_Sqrt( retValue ) );
        retValue = qFP16_Atan( retValue );
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_Acos( qFP16_t x )
{
    return ( qFP16.f_pi_2 - qFP16_Asin( x ) );
}
/*============================================================================*/
qFP16_t qFP16_Cosh( qFP16_t x )
{
    qFP16_t retValue = qFP16.overflow;
    qFP16_t epx, enx;

    if ( 0 == x ) {
        retValue = qFP16.one;
    }
    else if ( ( x >= intern.exp_max ) || ( x <= -intern.exp_max ) ) {
        retValue = fp->max;
    }
    else {
        epx = qFP16_Exp( x );
        enx = qFP16_Exp( -x );
        if ( ( qFP16.overflow != epx ) && ( qFP16.overflow != enx ) ) {
            retValue = epx + enx;
            /*cppcheck-suppress misra-c2012-10.1 */
            retValue = ( retValue >> 1 );
        }
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_Sinh( qFP16_t x )
{
    qFP16_t retValue = qFP16.overflow;
    qFP16_t epx, enx;

    if ( 0 == x ) {
        retValue = qFP16.one;
    }
    else if ( x >= intern.exp_max ) {
        retValue = fp->max;
    }
    else if ( x <= -intern.exp_max ) {
        retValue = -fp->max;
    }
    else {
        epx = qFP16_Exp( x );
        enx = qFP16_Exp( -x );
        if ( ( qFP16.overflow != epx ) && ( qFP16.overflow != enx ) ) {
            retValue = epx - enx;
            /*cppcheck-suppress misra-c2012-10.1 */
            retValue = ( retValue >> 1 );
        }
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_Tanh( qFP16_t x )
{
    qFP16_t retValue, epx, enx;

    if ( 0 == x ) {
        retValue = 0;
    }
    else if ( x >  intern.f_6_5 ) { /* tanh for any x>6.5 ~= 1*/
        retValue = qFP16.one;
    }
    else if ( x < -intern.f_6_5 ) { /* tanh for any x<6.5 ~= -1*/
        retValue = -qFP16.one;
    }
    else {
        retValue = qFP16_Abs( x );
        epx = qFP16_Exp( retValue );
        enx = qFP16_Exp( -retValue );
        retValue = qFP16_Div( epx - enx, epx + enx );
        retValue = ( x > 0 ) ? retValue : -retValue;
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_Polyval( const qFP16_t * const p,
                       const size_t n,
                       const qFP16_t x )
{
    qFP16_t fx;
    size_t i;
    /*polynomial evaluation using Horner's method*/
    fx = p[ 0 ];
    for ( i = 1U ; i < n ; ++i ) {
        qFP16_t tmp = qFP16_Mul( fx, x );

        if ( qFP16.overflow == tmp ) {
            fx = qFP16.overflow;
            break;
        }
        fx =  qFP16_Add( tmp , p[ i ] );
    }

    return fx;
}
/*============================================================================*/
qFP16_t qFP16_IPow( const qFP16_t x,
                    const qFP16_t y )
{
    qFP16_t retValue;
    qFP16_t n;
    int32_t i;

    retValue = qFP16.one;
    /*cppcheck-suppress misra-c2012-10.1 */
    n = y >> 16;
    if ( 0 == n ) {
        retValue = qFP16.one;
    }
    else if ( qFP16.one == n ) {
        retValue = x;
    }
    else {
        for ( i = 0 ; i < n ; ++i ) {
            retValue = qFP16_Mul( x, retValue );
            if ( qFP16.overflow == retValue ) {
                break;
            }
        }
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_Pow( const qFP16_t x,
                   const qFP16_t y )
{
    qFP16_t retValue = qFP16.overflow;

    if ( ( 0U == ( (uint32_t)y & intern.fraction_mask ) ) && ( y > 0 ) ) {
        /*handle integer exponent explicitly*/
        retValue = qFP16_IPow( x, y );
    }
    else {
        qFP16_t tmp;
        tmp = qFP16_Mul( y, qFP16_Log( qFP16_Abs( x ) ) );
        if ( qFP16.overflow != tmp ) {
            retValue = qFP16_Exp( tmp );
            if ( x < 0 ) {
                retValue = -retValue;
            }
        }
    }

    return retValue;
}
/*============================================================================*/
char* qFP16_FPToA( const qFP16_t num,
                   char *str,
                   int decimals )
{
    char *retValue = str;

    if ( qFP16.overflow == num ) {
        str[ 0 ] = 'o';
        str[ 1 ] = 'v';
        str[ 2 ] = 'e';
        str[ 3 ] = 'r';
        str[ 4 ] = 'f';
        str[ 5 ] = 'l';
        str[ 6 ] = 'o';
        str[ 7 ] = 'w';
        str[ 8 ] = '\0';
    }
    else {
        const uint32_t iScales[ 6 ] = { 1U, 10U, 100U, 1000U, 10000U, 100000U };
        uint32_t uValue, fPart, scale;
        int32_t iPart;

        uValue = (uint32_t)( ( num >= 0 ) ? num : -num );
        if ( num < 0 ) {
            *str++ = '-';
        }

        iPart = (int32_t)( uValue >> 16 );
        fPart = uValue & intern.fraction_mask;
        if ( decimals > 5 ) {
            decimals = 5;
        }
        if ( decimals < 0 ) {
            decimals = 0;
        }
        scale = iScales[ decimals ];
        fPart = (uint32_t)qFP16_Mul( (qFP16_t)fPart, (qFP16_t)scale );

        if ( fPart >= scale ) {
            iPart++;
            fPart -= scale;
        }
        str = qFP16_itoa( str, 10000, (uint32_t)iPart, 1U );

        if ( 1U != scale ) {
            *str++ = '.';
            str = qFP16_itoa( str, scale/10U, fPart, 0U );
        }
        *str = '\0';
    }

    return retValue;
}
/*============================================================================*/
qFP16_t qFP16_AToFP( const char *s )
{
    uint8_t neg;
    uint32_t iPart = 0U, fPart = 0U, scale = 1U, digit;
    int32_t count = 0;
    qFP16_t retValue = qFP16.overflow;
    bool point_seen = false, overflow = false, badchr = false;
    char c;

    /*cstat -MISRAC2012-Dir-4.11_h*/
    while ( 0 != isspace( (int)*s ) ) {
        s++; /*discard whitespaces*/
    }

    neg = ( '-' == *s ) ? 1U : 0U;
    if ( ( '+' == *s ) || ( '-' == *s ) ) {
        s++; /*move to the next sign*/
    }

    for ( c = s[ 0 ] ; '\0' != c ; c = s[ 0 ] ) {
        if ( '.' == c ) {
            point_seen = true;
        }
        else if ( 0 != isdigit( (int)c ) ) {
            digit = (uint32_t)c - (uint32_t)'0';
            if ( point_seen ) { /* Decode the fractional part */
                scale *= 10U;
                fPart *= 10U;
                fPart += digit;
            }
            else { /* Decode the decimal part */
                iPart *= 10U;
                iPart += digit;
                ++count;
                overflow = ( ( 0 == count ) || ( count > 5 ) ||
                             ( iPart > 32768U ) ||
                             ( ( 0U == neg ) && ( iPart > 32767U ) ) );
            }
        }
        else {
            badchr = true;
        }
        if ( overflow || badchr ) {
            break;
        }
        s++;
    }
    if ( false == overflow ) {
        /*cppcheck-suppress misra-c2012-10.1 */
        retValue = (qFP16_t)iPart << 16;
        retValue += qFP16_Div( (qFP16_t)fPart, (qFP16_t)scale );
        retValue = ( 1U == neg ) ? -retValue : retValue;
    }
    /*cstat +MISRAC2012-Dir-4.11_h*/
    return retValue;
}
/*============================================================================*/
static uint32_t qFP16_clz32( uint32_t x )
{
#if defined( __GNUC__ ) || defined( __clang__ )
    return (uint32_t)__builtin_clz( x );
#else
    uint32_t n = 0U;

    if ( 0U == ( x & 0xFFFF0000U ) ) {
        n += 16U;
        x <<= 16U;
    }
    if ( 0U == ( x & 0xFF000000U ) ) {
        n += 8U;
        x <<= 8U;
    }
    if ( 0U == ( x & 0xF0000000U ) ) {
        n += 4U;
        x <<= 4U;
    }
    if ( 0U == ( x & 0xC0000000U ) ) {
        n += 2U;
        x <<= 2U;
    }
    if ( 0U == ( x & 0x80000000U ) ) {
        n += 1U;
    }

    return n;
#endif
}
/*============================================================================*/
static int64_t qFP16_log_mantissa_q31( const uint32_t m )
{
    /* Reciprocals round(2^31 / (1 + i/16)) and exact -ln(r_i / 2^31) in Q31 */
    static const uint32_t r_tab[ 17 ] = {
        2147483648U, 2021161080U, 1908874354U, 1808407283U,
        1717986918U, 1636178018U, 1561806289U, 1493901668U,
        1431655765U, 1374389535U, 1321528399U, 1272582903U,
        1227133513U, 1184818564U, 1145324612U, 1108378657U,
        1073741824U
    };
    static const int32_t l_tab[ 17 ] = {
        0,          130190385,  252937143,  369045616,
        479197128,  583973207,  683874181,  779333614,
        870729690,  958394255,  1042620095, 1123666832,
        1201765754, 1277123790, 1349926818, 1420342425,
        1488522236
    };
    uint32_t idx = ( ( m - 0x80000000U ) + 0x04000000U ) >> 27U;
    uint64_t prod = ( (uint64_t)m * (uint64_t)r_tab[ idx ] ) >> 31U;
    int64_t z = (int64_t)prod - 2147483648LL;
    int64_t p;

    /* Degree-4 Horner for ln(1 + z) on |z| <= 1/32 in Q31 */
    p = -536870912LL;
    /*cppcheck-suppress misra-c2012-10.1 */
    p = 715827883LL   + ( ( p * z ) >> 31 );
    /*cppcheck-suppress misra-c2012-10.1 */
    p = -1073741824LL + ( ( p * z ) >> 31 );
    /*cppcheck-suppress misra-c2012-10.1 */
    p = 2147483648LL  + ( ( p * z ) >> 31 );

    /*cppcheck-suppress misra-c2012-10.1 */
    return (int64_t)l_tab[ idx ] + ( ( p * z ) >> 31 );
}
/*============================================================================*/
static qFP16_t qFP16_q31_to_fp( const int64_t val )
{
    qFP16_t retValue;

    if ( 1U == fp->rounding ) {
        int64_t rounded = val + ( ( val >= 0 ) ? (int64_t)0x4000 : (int64_t)0x3FFF );
        /*cppcheck-suppress misra-c2012-10.1 */
        retValue = (qFP16_t)( rounded >> 15 );
    }
    else {
        /*cppcheck-suppress misra-c2012-10.1 */
        retValue = ( val >= 0 ) ? (qFP16_t)( val >> 15 )
                                : -(qFP16_t)( ( -val ) >> 15 );
    }

    return retValue;
}
/*============================================================================*/
static char *qFP16_itoa( char *buf,
                         uint32_t scale,
                         uint32_t value,
                         uint8_t skip )
{
    while ( 0U != scale ) {
        uint32_t digit = ( value / scale );
        if ( ( 0U == skip ) || ( 0U != digit ) || ( 1U == scale ) ) {
            skip = 0U;
            /*cstat -MISRAC2012-Rule-10.2 -MISRAC2012-Rule-10.3*/
            *buf++ = (char)'0' + (char)digit;
            /*cstat +MISRAC2012-Rule-10.2 +MISRAC2012-Rule-10.3*/
            value %= scale;
        }
        scale /= 10U;
    }

    return buf;
}
/*============================================================================*/
static qFP16_t qFP16_Saturate( const qFP16_t nsInput,
                               const qFP16_t x,
                               const qFP16_t y )
{
    qFP16_t retValue = nsInput;

    if ( 1U == fp->saturate ) {
        if ( qFP16.overflow == nsInput ) {
            retValue = ( ( x >= 0 ) == ( y >= 0 ) ) ? fp->max : fp->min;
        }
    }

    return retValue;
}
/*============================================================================*/
/*cstat +MISRAC2012-Rule-10.8 +CERT-FLP34-C +MISRAC2012-Rule-1.3_n +MISRAC2012-Rule-10.1_R6 +ATH-shift-neg +CERT-INT34-C_c*/
