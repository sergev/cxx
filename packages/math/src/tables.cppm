// Tables for the elementary functions. Each value is the nearest one, in two parts. They were
// calculated with 400 bits by the Python package mpmath.
export module math:tables;

import core;
import :wide;

inline constexpr Wide wide_ln_2{0x1.62e42fefa39efp-1, 0x1.abc9e3b39803fp-56};
inline constexpr Wide wide_ln_10{0x1.26bb1bbb55516p+1, -0x1.f48ad494ea3e9p-53};
inline constexpr Wide wide_1_ln_2{0x1.71547652b82fep+0, 0x1.777d0ffda0d24p-56};
inline constexpr Wide wide_1_ln_10{0x1.bcb7b1526e50ep-2, 0x1.95355baaafad3p-57};
inline constexpr Wide wide_pi{0x1.921fb54442d18p+1, 0x1.1a62633145c07p-53};
inline constexpr Wide wide_pi_2{0x1.921fb54442d18p+0, 0x1.1a62633145c07p-54};
inline constexpr Wide wide_1_6{0x1.5555555555555p-3, 0x1.5555555555555p-57};
inline constexpr Wide wide_1_24{0x1.5555555555555p-5, 0x1.5555555555555p-59};

// ln(2) / 32 in three parts. The first two times a 17-bit integer are exact.
inline constexpr core::f64 ln_2_32[] = {0x1.62e42fefa0000p-6, 0x1.cf79abc9e0000p-45, 0x1.d9cc01f97b57ap-84};
// ln(2) in two parts. The first times an 11-bit integer is exact.
inline constexpr core::f64 ln_2_parts[] = {0x1.62e42fefa3800p-1, 0x1.ef35793c76730p-45};
// pi / 2 in four parts. The first three times a 20-bit integer are exact.
inline constexpr core::f64 pi_2_parts[] = {
    0x1.921fb54400000p+0,
    0x1.0b4611a600000p-34,
    0x1.3198a2e000000p-69,
    0x1.b839a252049c1p-104,
};

// 2^(i/32)
inline constexpr Wide exp_table[] = {
    {0x1.0000000000000p+0, 0}, {0x1.059b0d3158574p+0, 0x1.d73e2a475b465p-55},
    {0x1.0b5586cf9890fp+0, 0x1.8a62e4adc610bp-54}, {0x1.11301d0125b51p+0, -0x1.6c51039449b3ap-54},
    {0x1.172b83c7d517bp+0, -0x1.19041b9d78a76p-55}, {0x1.1d4873168b9aap+0, 0x1.e016e00a2643cp-54},
    {0x1.2387a6e756238p+0, 0x1.9b07eb6c70573p-54}, {0x1.29e9df51fdee1p+0, 0x1.612e8afad1255p-55},
    {0x1.306fe0a31b715p+0, 0x1.6f46ad23182e4p-55}, {0x1.371a7373aa9cbp+0, -0x1.63aeabf42eae2p-54},
    {0x1.3dea64c123422p+0, 0x1.ada0911f09ebcp-55}, {0x1.44e086061892dp+0, 0x1.89b7a04ef80d0p-59},
    {0x1.4bfdad5362a27p+0, 0x1.d4397afec42e2p-56}, {0x1.5342b569d4f82p+0, -0x1.07abe1db13cadp-55},
    {0x1.5ab07dd485429p+0, 0x1.6324c054647adp-54}, {0x1.6247eb03a5585p+0, -0x1.383c17e40b497p-54},
    {0x1.6a09e667f3bcdp+0, -0x1.bdd3413b26456p-54}, {0x1.71f75e8ec5f74p+0, -0x1.16e4786887a99p-55},
    {0x1.7a11473eb0187p+0, -0x1.41577ee04992fp-55}, {0x1.82589994cce13p+0, -0x1.d4c1dd41532d8p-54},
    {0x1.8ace5422aa0dbp+0, 0x1.6e9f156864b27p-54}, {0x1.93737b0cdc5e5p+0, -0x1.75fc781b57ebcp-57},
    {0x1.9c49182a3f090p+0, 0x1.c7c46b071f2bep-56}, {0x1.a5503b23e255dp+0, -0x1.d2f6edb8d41e1p-54},
    {0x1.ae89f995ad3adp+0, 0x1.7a1cd345dcc81p-54}, {0x1.b7f76f2fb5e47p+0, -0x1.5584f7e54ac3bp-56},
    {0x1.c199bdd85529cp+0, 0x1.11065895048ddp-55}, {0x1.cb720dcef9069p+0, 0x1.503cbd1e949dbp-56},
    {0x1.d5818dcfba487p+0, 0x1.2ed02d75b3707p-55}, {0x1.dfc97337b9b5fp+0, -0x1.1a5cd4f184b5cp-54},
    {0x1.ea4afa2a490dap+0, -0x1.e9c23179c2893p-54}, {0x1.f50765b6e4540p+0, 0x1.9d3e12dd8a18bp-54},
};

// ln(1 + i/64)
inline constexpr Wide log_table[] = {
    {0, 0}, {0x1.fc0a8b0fc03e4p-7, -0x1.83092c59642a1p-62},
    {0x1.f829b0e783300p-6, 0x1.33e3f04f1ef23p-60}, {0x1.77458f632dcfcp-5, 0x1.18d3ca87b9296p-59},
    {0x1.f0a30c01162a6p-5, 0x1.85f325c5bbacdp-59}, {0x1.341d7961bd1d1p-4, -0x1.b599f227becbbp-58},
    {0x1.6f0d28ae56b4cp-4, -0x1.906d99184b992p-58}, {0x1.a926d3a4ad563p-4, 0x1.942f48aa70ea9p-58},
    {0x1.e27076e2af2e6p-4, -0x1.61578001e0162p-60}, {0x1.0d77e7cd08e59p-3, 0x1.9a5dc5e9030acp-57},
    {0x1.29552f81ff523p-3, 0x1.301771c407dbfp-57}, {0x1.44d2b6ccb7d1ep-3, 0x1.9f4f6543e1f88p-57},
    {0x1.5ff3070a793d4p-3, -0x1.bc60efafc6f6ep-58}, {0x1.7ab890210d909p-3, 0x1.be36b2d6a0608p-59},
    {0x1.9525a9cf456b4p-3, 0x1.d904c1d4e2e26p-57}, {0x1.af3c94e80bff3p-3, -0x1.398cff3641985p-58},
    {0x1.c8ff7c79a9a22p-3, -0x1.4f689f8434012p-57}, {0x1.e27076e2af2e6p-3, -0x1.61578001e0162p-59},
    {0x1.fb9186d5e3e2bp-3, -0x1.caaae64f21acbp-57}, {0x1.0a324e27390e3p-2, 0x1.7dcfde8061c03p-56},
    {0x1.1675cababa60ep-2, 0x1.ce63eab883717p-61}, {0x1.22941fbcf7966p-2, -0x1.76f5eb09628afp-56},
    {0x1.2e8e2bae11d31p-2, -0x1.8f4cdb95ebdf9p-56}, {0x1.3a64c556945eap-2, -0x1.c68651945f97cp-57},
    {0x1.4618bc21c5ec2p-2, 0x1.f42decdeccf1dp-56}, {0x1.51aad872df82dp-2, 0x1.3927ac19f55e3p-59},
    {0x1.5d1bdbf5809cap-2, 0x1.4236383dc7fe1p-56}, {0x1.686c81e9b14afp-2, -0x1.ddea0f7f58e3dp-57},
    {0x1.739d7f6bbd007p-2, -0x1.8c76ceb014b04p-56}, {0x1.7eaf83b82afc3p-2, 0x1.92ce979ed2950p-56},
    {0x1.89a3386c1425bp-2, -0x1.29639dfbbf0fbp-56}, {0x1.947941c2116fbp-2, -0x1.16cc8bae0bbe4p-56},
    {0x1.9f323ecbf984cp-2, -0x1.a92e513217f5cp-59}, {0x1.a9cec9a9a084ap-2, -0x1.cadec02b436afp-56},
    {0x1.b44f77bcc8f63p-2, -0x1.cd04495459c78p-56}, {0x1.beb4d9da71b7cp-2, -0x1.0f3c590a887cap-59},
    {0x1.c8ff7c79a9a22p-2, -0x1.4f689f8434012p-56}, {0x1.d32fe7e00ebd5p-2, 0x1.877b232fafa37p-56},
    {0x1.dd46a04c1c4a1p-2, -0x1.0467656d8b892p-56}, {0x1.e744261d68788p-2, -0x1.c825c90c344b9p-58},
    {0x1.f128f5faf06edp-2, -0x1.328df13bb38c3p-56}, {0x1.faf588f78f31fp-2, -0x1.328260d8abca0p-57},
    {0x1.02552a5a5d0ffp-1, -0x1.cb1cb51408c00p-56}, {0x1.0723e5c1cdf40p-1, 0x1.395e58e2445bbp-55},
    {0x1.0be72e4252a83p-1, -0x1.259da11330801p-55}, {0x1.109f39e2d4c97p-1, -0x1.0e09b27a4373ap-60},
    {0x1.154c3d2f4d5eap-1, -0x1.59c33171a6876p-55}, {0x1.19ee6b467c96fp-1, -0x1.9d1a11443f10cp-56},
    {0x1.1e85f5e7040d0p-1, 0x1.ef62cd2f9f1e3p-56}, {0x1.23130d7bebf43p-1, -0x1.f48725e374d6ep-55},
    {0x1.2795e1289b11bp-1, -0x1.487c0c246978ep-57}, {0x1.2c0e9ed448e8cp-1, -0x1.1a158f3917586p-55},
    {0x1.307d7334f10bep-1, 0x1.fb590a1f566dap-57}, {0x1.34e289d9ce1d3p-1, 0x1.6eb92d885ce4fp-57},
    {0x1.393e0d3562a1ap-1, -0x1.58eef67f2483ap-55}, {0x1.3d9026a7156fbp-1, -0x1.6fef670bd4b62p-55},
    {0x1.41d8fe84672aep-1, 0x1.9192f30bd1806p-55}, {0x1.4618bc21c5ec2p-1, 0x1.f42decdeccf1dp-55},
    {0x1.4a4f85db03ebbp-1, 0x1.13dfa3d3761b6p-60}, {0x1.4e7d811b75bb1p-1, -0x1.8d3d9ea6e9ea9p-55},
    {0x1.52a2d265bc5abp-1, -0x1.1883750ea4d0ap-57}, {0x1.56bf9d5b3f399p-1, 0x1.0471885cd8ff3p-55},
    {0x1.5ad404c359f2dp-1, -0x1.35955683f7196p-59}, {0x1.5ee02a9241675p-1, 0x1.c358257f49082p-55},
};

// atan(i/32)
inline constexpr Wide atan_table[] = {
    {0, 0}, {0x1.ffd55bba97625p-6, -0x1.5ec431444912cp-60},
    {0x1.ff55bb72cfdeap-5, -0x1.c934d86d23f1dp-60}, {0x1.7ee182602f10fp-4, -0x1.cfb654c0c3d98p-58},
    {0x1.fd5ba9aac2f6ep-4, -0x1.cd37686760c17p-59}, {0x1.3d6eee8c6626cp-3, 0x1.61a3b0ce9281bp-57},
    {0x1.7b97b4bce5b02p-3, 0x1.347b0b4f881cap-58}, {0x1.b90d7529260a2p-3, 0x1.17b10d2e0e5abp-61},
    {0x1.f5b75f92c80ddp-3, 0x1.8ab6e3cf7afbdp-57}, {0x1.18bf5a30bf178p-2, 0x1.30ca4748b1bf9p-57},
    {0x1.362773707ebccp-2, -0x1.963a544b672d8p-57}, {0x1.530ad9951cd4ap-2, -0x1.2566480884082p-57},
    {0x1.6f61941e4def1p-2, -0x1.c63aae6f6e918p-56}, {0x1.8b24d394a1b25p-2, 0x1.b6d0ba3748fa8p-56},
    {0x1.a64eec3cc23fdp-2, -0x1.24dec1b50b7ffp-56}, {0x1.c0db4c94ec9f0p-2, -0x1.cc1ce70934c34p-56},
    {0x1.dac670561bb4fp-2, 0x1.a2b7f222f65e2p-56}, {0x1.f40dd0b541418p-2, -0x1.a3992dc382a23p-57},
    {0x1.0657e94db30d0p-1, -0x1.d5b495f6349e6p-56}, {0x1.1255d9bfbd2a9p-1, -0x1.2bdaee1c0ee35p-58},
    {0x1.1e00babdefeb4p-1, -0x1.928df287a668fp-58}, {0x1.2958e59308e31p-1, -0x1.09e73b0c6c087p-56},
    {0x1.345f01cce37bbp-1, 0x1.1021137c71102p-55}, {0x1.3f13fb89e96f4p-1, 0x1.ecf8b492644f0p-56},
    {0x1.4978fa3269ee1p-1, 0x1.2419a87f2a458p-56}, {0x1.538f57b89061fp-1, -0x1.1bb74abda520cp-55},
    {0x1.5d58987169b18p-1, 0x1.0028e4bc5e7cap-57}, {0x1.66d663923e087p-1, -0x1.6ea6febe8bbbap-56},
    {0x1.700a7c5784634p-1, -0x1.8c34d25aadef6p-56}, {0x1.78f6bbd5d315ep-1, 0x1.406a089803740p-55},
    {0x1.819d0b7158a4dp-1, -0x1.bf76229d3b917p-56}, {0x1.89ff5ff57f1f8p-1, -0x1.55b9a5e177a1bp-55},
    {0x1.921fb54442d18p-1, 0x1.1a62633145c07p-55},
};

// 64 zero bits, and then the bits of 2 / pi after the point.
inline constexpr core::u64 two_over_pi[] = {
    0x0000000000000000,
    0xa2f9836e4e441529, 0xfc2757d1f534ddc0, 0xdb6295993c439041, 0xfe5163abdebbc561,
    0xb7246e3a424dd2e0, 0x06492eea09d1921c, 0xfe1deb1cb129a73e, 0xe88235f52ebb4484,
    0xe99c7026b45f7e41, 0x3991d639835339f4, 0x9c845f8bbdf9283b, 0x1ff897ffde05980f,
    0xef2f118b5a0a6d1f, 0x6d367ecf27cb09b7, 0x4f463f669e5fea2d, 0x7527bac7ebe5f17b,
    0x3d0739f78a5292ea, 0x6bfb5fb11f8d5d08, 0x56033046fc7b6bab,
};
