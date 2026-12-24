#include "core/render/dictionary_style.h"

namespace WordHelper {
namespace {

// 必应词典内容块样式表。
//
// 来源：必应词典页面（https://www.bing.com/dict/search?q=<word>）头部 <style> 块中
// 与词典内容块（div.bd_result_full contentPadding）相关的规则，来源页面样例见
// samples/*.html 与 docs/design.md 第 5.5 节。
//
// 该样式表不随单词抓取、也不写入 cache.db：它对所有单词通用，因此写死在这里，
// 保证桌面端与 Android 端渲染出完全一致的排版。
//
// 图标一律指向应用内资源（桌面 qrc:///wordhelper/...，Android 渲染前替换为
// https://appassets.androidplatform.net/wordhelper/...），不会加载任何远程资源。
const char* const kStyleCss =
    R"CSS(html{--vgm:6px;--mms:11px;--pbm:18px;--ndr:24px;--qbh:28px;--ntc:20px;--txm:1px;--kyw:6px}
html{--mtp:0px;--kjh:400}
html{--ttx:#f9f9f9;--bbw:#666;--rgk:#71777d;--rtc:rgba(0,0,0,.55);--fvn:rgba(0,0,0,.8);--hlc:#666;--gdr:#444}
html{--flr:cubic-bezier(.3,0,.3,1);--sqn:cubic-bezier(0,.2,.6,.6);--jwp:linear-gradient(180deg,var(--fnr) 0%,var(--vdl) 60%);--jcv:linear-gradient(180deg,var(--hkb) 0%,var(--lpw) 45%);--xdm:linear-gradient(180deg,var(--hkb) 0%,var(--lpw) 60%);--fnp:radial-gradient(194.25% 124.52% at 0% 100%,var(--jxy) 15%,var(--sqh) 100%);--lcg:linear-gradient(180deg,var(--jhy) 60%,var(--bqd) 100%);--yxc:800ms;--chv:1200ms;--xbq:#fff;--kgj:0 0 0 1px rgba(0,0,0,.05);--wwy:0 0 0 1px rgba(0,0,0,.05),0 4px 12px 1px rgba(0,0,0,.14);--lsf:0 0 0 1px rgba(0,0,0,.05),0 4px 12px 1px rgba(0,0,0,.14);--trw:linear-gradient(90deg,var(--nvr) 85%,var(--yrp) 100%);--ynp:normal 700 16px/22px var(--lfd);--mgb:normal 400 14px/22px var(--lfd);--smq:normal 400 14px/22px "cascadia code",ui-monospace,sfmono-regular,consolas,monospace;--fcx:normal 700 14px/22px var(--lfd);--mgn:normal 400 20px/26px var(--lfd);--hbh:normal 700 20px/26px var(--lfd);--hdc:normal 400 24px/32px var(--lfd)}
html{--xgm:4px;--mbj:4px;--yvd:4px;--lxd:20px;--mkh:16px;--bdx:16px;--fcs:4px;--ghx:normal 400 54px/64px var(--lfd);--wgg:normal 700 54px/64px var(--lfd);--dtq:normal 400 40px/48px var(--lfd);--bbb:normal 700 40px/48px var(--lfd);--gsx:normal 400 36px/48px var(--lfd);--mnp:normal 700 36px/48px var(--lfd);--mns:normal 400 24px/32px var(--lfd);--dmw:normal 700 24px/32px var(--lfd)}
html{--czt:#fff;--qxj:#f5f5f5;--gvs:rgba(255,255,255,1);--rwk:rgba(255,255,255,1);--dnl:rgba(0,0,0,.03);--qmp:rgba(0,0,0,.08);--sqh:rgba(0,0,0,0);--hkb:rgba(255,255,255,0);--syn:rgba(0,0,0,.1);--fnf:rgba(0,0,0,.8);--lnf:rgba(0,0,0,.75);--kdb:rgba(0,0,0,1);--xvj:rgba(245,245,245,1);--zkq:rgba(235,235,235,1);--qzw:rgba(255,255,255,1);--gsd:rgba(255,255,255,1);--klr:rgba(255,255,255,1);--tfl:#f5f5f5;--jbx:rgba(255,255,255,1);--bsr:rgba(255,255,255,1);--jtq:rgba(255,255,255,0);--yhm:rgba(255,255,255,0);--scy:rgba(0,0,0,.75);--jxd:rgba(0,0,0,.8);--rnw:#444;--jvf:#f5f5f5;--hps:#4007a2;--vsc:rgba(255,255,255,1);--nvy:rgba(255,255,255,.85);--wxx:#c66a00;--xnn:#be5a00;--qvg:#fff1e9;--xfj:#0072f0;--lvx:#0078d4;--bjj:#edf4fe;--pyr:#e0e0e0;--ybg:#4a4a4a;--wwq:#f5f5f5;--prr:#008935;--jld:#006d21;--gll:#edf6e8;--mvr:#987aee;--ccy:#7750d0;--xdt:#f5f3fe;--hqf:#d94a4b;--yyl:#c80000;--gcq:#fff0ef;--pjr:#f9ad01;--jnp:#c87c00;--flg:#fdf3dd;--xtj:#be5a00;--hnv:#a84300;--mmt:#ac6324;--rwv:#005aa1;--xxq:#003660;--pqv:#0d71ea;--qvc:#3a3a3a;--bdv:#272320;--wgx:#6e6e6e;--bmd:#006d21;--mpc:#004d1a;--krv:#2c8543;--nhm:#653fb7;--kfp:#4d3389;--vmb:#7750d0;--mxl:#c80000;--rhy:#800000;--dpf:#ca4c48;--ttl:#d89b3a;--fxh:#a25a02;--rkx:#f9ad01;--pch:#be5a00;--kgc:#a84300;--yyw:#ac6324;--dhy:#005aa1;--ygk:#003660;--rdv:#0d71ea;--gnr:#3a3a3a;--ytb:#272320;--gjd:#6e6e6e;--kcd:#006d21;--skh:#004d1a;--frm:#2c8543;--skq:#c80000;--dwg:#800000;--jwg:#ca4c48;--xlx:#d89b3a;--cjc:#a25a02;--hkg:#f9ad01;--pdx:#000;--jdw:rgba(255,255,255,.8);--kfg:rgba(255,255,255,1);--hyv:rgba(255,255,255,.6);--hys:rgba(255,255,255,1);--knn:rgba(0,0,0,.92);--dyk:rgba(0,0,0,.84);--xlk:#000;--vkr:0 8px 12px 0 rgba(0,0,0,.08),0 4px 8px 0 rgba(0,0,0,.03),0 0 1px 0 rgba(0,0,0,.08),0 8px 24px 0 rgba(244,190,146,.18);--fgm:0 4px 6px 0 rgba(0,0,0,.08),0 2px 4px 0 rgba(0,0,0,.03),0 0 1px 0 rgba(0,0,0,.08),0 4px 12px 0 rgba(244,190,146,.18);--qjx:0 1px 3px 0 rgba(0,0,0,.15),0 0 0 0 rgba(0,0,0,0),0 0 1px 0 rgba(0,0,0,.15),0 2px 6px 0 rgba(244,190,146,.18);--pyj:#800000;--qyc:#444;--tbs:#004d1a;--vrs:rgba(0,0,0,.1);--kpf:rgba(0,0,0,.05);--ksf:rgba(0,0,0,.1);--wpr:rgba(0,0,0,.2);--msb:rgba(0,0,0,.08);--lsw:rgba(0,0,0,.2);--yrp:rgba(0,0,0,0)}
html{--ctm:#f3f9fe;--dbj:#ecf5fe;--dpy:#f9fcff;--vdl:#f3f9fe;--flh:#ecf5fe;--jgm:#e6f2fe;--mbk:#f3f9fe;--hvx:#e3ecf3;--rsg:#eaf1f7;--hbd:#0b497f;--mkf:#f7f7f7;--rwg:#e3ecf3;--jhw:#dce6ef;--pyy:#e1f0fd;--cjn:#f5f5f5;--ggn:#ebebeb;--vys:#e3ecf3;--yxp:#dce6ef;--nbn:#eaf1f7;--mvn:rgba(255,255,255,0);--whw:#f3f9fe;--qvy:#f3f9fe;--zfy:#ecf5fe;--rcz:#f9fcff;--fnr:rgba(243,249,254,0);--mgq:#d5eafd;--tps:#cfe7fc;--qgj:#dbedfd;--cnn:rgba(0,0,0,.92);--prx:rgba(0,0,0,.84);--hvm:#000;--vyh:#d5eafd;--kky:#cfe7fc;--fks:#dbedfd;--jhy:#0b497f;--bqd:#025fa8;--hmd:#0b497f;--bmc:#0b497f;--khb:rgba(248,244,241,.85);--trn:#e3ecf3;--vnq:#dce6ef;--xyj:#cedce8;--wnd:#e3ecf3;--cqv:#dce6ef;--dwm:#cedce8;--vrg:#00569a;--kst:#025fa8;--rys:#0b497f;--btx:#000;--jdx:#f8f4f1;--dtr:#cedce8;--yqk:#0b497f;--bdz:#00569a;--wjd:#00569a}
html{--jbt:24px;--jpt:20px;--wfh:0px;--bgv:16px;--lmr:28px;--mqq:12px;--fyf:32px;--qfv:8px;--ycv:4px}
html{--rjw:#ddedff;--vnk:#c6e1ff;--bwq:#9dccff;--tvc:#0270c5;--txv:#0265b2;--lyr:#025fa8;--kbh:#0b497f;--hbw:#f9fcff;--gnb:#f3f9fe;--lyb:#ecf5fe;--ycy:#dbedfd;--ytg:#d5eafd;--clr:#cfe7fc;--qnc:#1b3c5e;--wpv:#1d2e43;--nlt:#1b2530;--hyr:rgba(0,0,0,.8);--qhz:rgba(0,0,0,.7);--vlp:#000;--xdn:#f9fcff;--wmm:#fff;--rjy:#f5f5f5;--cfs:#ebebeb;--yfx:#fff;--fsn:#ebebeb;--vlx:#d7d7d7;--tqw:#f5f5f5;--bqf:#ecf5fe;--mjq:#e6f2fe;--ryw:#f3f9fe;--tkn:#ecf5fe;--vtb:#e3ecf3;--wrq:#dce6ef;--bfl:#eaf1f7;--mcm:#f3f9fe;--whq:#ecf5fe;--vth:#f9fcff;--vgs:#fff;--cvp:rgba(0,0,0,.15);--wbn:rgba(0,0,0,.45);--vjm:rgba(0,0,0,.55);--ylj:rgba(0,0,0,.6);--jnc:rgba(0,0,0,.65);--msf:rgba(0,0,0,.7);--fjb:rgba(0,0,0,.75);--hdb:rgba(0,0,0,.8);--kkl:rgba(0,0,0,.1);--xtd:rgba(0,0,0,.2);--vcp:rgba(0,0,0,.3);--rcw:rgba(0,0,0,.4);--wjx:rgba(0,0,0,.05);--xgw:rgba(0,0,0,.5);--tbf:rgba(0,0,0,.6);--thk:rgba(0,0,0,.7);--njl:rgba(0,0,0,.8);--hsx:rgba(0,0,0,.9);--krm:#4791f7;--jlc:#029edb;--jfc:#32ad52;--mtm:#d57702;--gfj:#e15e8c;--myq:#987aee;--jkv:#e7615b;--xmy:#07a6ae;--djn:rgba(0,0,0,.1);--tqd:#0159ba;--qsr:#127323;--nqj:#8a4b01;--thl:#b8505b;--gqj:#026b70;--dnj:#8c6801}
html{--kmd:12px;--ntv:8px}
html{--ghw:16px;--vlq:4px;--cck:8px;--mnf:20px;--djw:8px}
html{--dvn:rgba(0,0,0,.8);--hlg:rgba(0,0,0,1);--ccv:rgba(0,0,0,.6);--kcp:rgba(255,255,255,1);--bsg:rgba(255,255,255,.6);--kgq:rgba(255,255,255,1);--gbh:#f5f5f5;--ylt:#ededed;--whm:rgba(255,255,255,1);--nqv:rgba(255,255,255,1)}
html{--qlk:#cedce8;--sdd:#00569a;--llt:#025fa8;--pvr:#0b497f;--hkl:#00569a;--scr:#025fa8;--gqh:#0b497f;--hjq:rgba(255,255,255,1)}
html{--vkh:300ms;--jcy:400ms;--llj:1000ms;--hvl:50ms;--ybt:100ms;--sph:200ms;--wtj:cubic-bezier(.2,1.5,.4,1);--btq:cubic-bezier(0,0,0,1);--cgx:cubic-bezier(.14,1,.34,1);--kjm:cubic-bezier(.6,0,.75,.4);--nwq:20px;--ylf:0px;--tmg:cubic-bezier(0,0,1,1);--ckc:20px;--dhr:16px;--yxs:0px;--wtr:12px;--wmr:24px;--vsx:8px;--fvj:4px;--tmx:2px;--bwj:cubic-bezier(.33,0,0,1);--lwq:0 1px 3px 0 rgba(0,0,0,.15);--gff:-5px 4px 12px 0 rgba(0,0,0,.1);--qwv:0 0 0 1px rgba(0,0,0,.04),0 3px 1px 0 rgba(0,0,0,.06),0 3px 8px 0 rgba(0,0,0,.15);--cjp:-5px 4px 12px 0 rgba(0,0,0,.1)}
html{--ndc:8px;--wkm:4px;--xns:8px;--whh:4px;--dfn:4px;--ggf:2px;--cvf:2px;--ggk:4px;--wmx:4px;--fvx:4px;--rgd:4px;--vss:36px;--mvp:2px;--gwg:8px;--fdx:4px;--dyd:48px;--dqw:80px;--bvr:12px;--qwd:16px;--dqr:12px;--qbw:12px;--kcm:8px;--cyy:4px;--hjm:3px;--dyq:3px;--qdd:8px;--mrd:2px;--brb:8px}
)CSS"
    R"CSS(html{--qsj:#f5f5f5;--jch:#ededed;--ksd:#fff;--rlp:#f5f5f5;--ggw:rgba(255,255,255,1);--jxy:rgba(0,0,0,.6);--xpb:rgba(0,0,0,.2);--ycd:#f5f5f5;--dwt:#ededed;--jcn:rgba(255,255,255,1);--qxd:rgba(255,255,255,1);--msm:rgba(0,0,0,1);--prm:#0159ba;--kpq:rgba(0,0,0,.1);--fyl:#444;--tvh:rgba(0,0,0,.75);--wpk:rgba(255,255,255,1);--gpp:rgba(0,0,0,.3);--wwk:rgba(0,0,0,1);--ldk:0 1px 3px 0 rgba(0,0,0,.15);--jwf:0 .5px .5px .5px #fff inset,0 1px 3px 0 rgba(0,0,0,.15);--mnh:0 0 0 1px rgba(0,0,0,.05),0 4px 12px 1px rgba(0,0,0,.14);--vxh:0 0 0 1px rgba(0,0,0,.05),0 4px 12px 1px rgba(0,0,0,.14);--tqv:0 0 0 1px rgba(0,0,0,.05),0 4px 12px 1px rgba(0,0,0,.14);--tdh:#0078d4;--nfk:#c80000;--fwt:#c80000;--dbk:#c80000;--kpk:#efeae7;--tdq:#006d21;--xmr:#006d21;--myb:#006d21;--mnm:#be5a00;--vck:#be5a00;--qdy:#be5a00;--wgc:rgba(0,0,0,.1);--nmc:rgba(0,0,0,.1);--jgy:rgba(0,0,0,.2);--csv:rgba(0,0,0,.08)}
html{--pqw:#f7f7f7;--ltq:#ecf5fe;--rbg:#e6f2fe;--hpx:#f3f9fe;--wsm:#f9f9f9;--pmy:#f5f5f5;--lpw:#fff;--cpw:#f5f5f5;--brp:#f8f4f1;--lwd:rgba(0,0,0,.92);--fnm:rgba(0,0,0,.84);--xqr:#000;--hjw:#00569a;--lgj:#025fa8;--mfd:#0b497f;--lxh:rgba(255,255,255,.6);--sqf:#dbedfd;--qdm:#d5eafd;--knd:#fff;--kpv:rgba(255,255,255,.6);--xqh:#f5f5f5;--hvc:#ebebeb;--nqh:#fff;--xnx:#eaf1f7;--lsj:#f7f7f7;--wbw:#f7f7f7;--ydc:#000;--cls:#ebebeb;--nvp:rgba(255,255,255,0);--kvw:rgba(255,255,255,0);--pnq:#fff;--jsr:rgba(0,0,0,.8);--bbc:rgba(0,0,0,.2);--lhj:rgba(0,0,0,.2);--rnm:rgba(0,0,0,.8);--wvb:#e3ecf3;--qky:#dce6ef;--tcx:#eaf1f7;--xlq:#eaf1f7;--bmk:#000;--rrb:#000;--hlm:#00569a;--tsv:#025fa8;--dny:#0b497f;--brq:rgba(0,0,0,.92);--spw:rgba(0,0,0,.84);--hxv:#000;--gcv:rgba(0,0,0,.92);--mkl:rgba(0,0,0,.84);--lym:#000;--vfb:rgba(0,0,0,.92);--dhm:rgba(0,0,0,.84);--hgk:#000;--jcm:rgba(0,0,0,.92);--jgw:rgba(0,0,0,.84);--flv:rgba(255,255,255,.92);--qxx:rgba(255,255,255,.84);--jmt:#fff;--rtq:rgba(255,255,255,.92);--hvj:rgba(255,255,255,.84);--svv:#fff;--bxt:rgba(0,0,0,.92);--dnv:rgba(0,0,0,.84);--svw:#000;--kmb:rgba(0,0,0,.92);--lnl:rgba(0,0,0,.84);--hwg:#000;--tkj:#191919;--hhv:#141414;--mny:#0159ba;--kfx:#fff;--ybd:#0b497f;--dhp:rgba(0,0,0,.2);--pwc:rgba(0,0,0,.2);--cbp:rgba(0,0,0,.2);--qmh:#00569a;--bcb:#0b497f}
html{--mpm:0 0 0 1px rgba(0,0,0,.05),0 2px 4px 1px rgba(0,0,0,.14);--clv:0 0 0 1px rgba(0,0,0,.08),0 2px 4px 1px rgba(0,0,0,.16);--cch:0 0 0 1px rgba(0,0,0,.05),0 2px 4px 1px rgba(0,0,0,.18);--bby:normal 400 18px/28px var(--lfd);--dxf:normal 700 18px/28px var(--lfd);--nqd:normal 400 16px/26px var(--lfd);--ghv:normal 700 16px/26px var(--lfd);--byp:normal 400 13px/20px var(--lfd);--lpj:normal 700 13px/20px var(--lfd);--tpr:normal 400 11px/13px var(--lfd);--hkj:normal 700 11px/13px var(--lfd);--nyg:normal 400 18px/22px var(--lfd);--vjd:normal 700 18px/22px var(--lfd)}
html{--lqb:16px}
html{--lfd:arial,helvetica,sans-serif}
html{--cjk:rgba(0,0,0,.75);--qhp:rgba(0,0,0,.6)}
html{--tjm:24px}
html{--ybw:-5px 4px 12px 0 rgba(0,0,0,.1)}
html{--dgm:9999px;--hxf:8px;--tdc:8px;--ktd:8px;--gtk:8px;--thc:8px;--cpl:8px;--cgq:4px;--mgg:4px;--nxv:4px;--nyf:8px;--hns:16px;--qnb:12px;--bkf:24px;--xsr:8px;--rcb:4px}
html{--rcg:rgba(255,255,255,1);--hws:#3d00a6;--sjd:rgba(0,0,0,1);--tjd:rgba(0,0,0,.8);--jmr:0 0 0 1px rgba(0,0,0,.1);--nvr:rgba(0,0,0,.1)}
html{--fjw:rgba(234,241,247,.6);--lhm:#e3ecf3;--dbr:#dce6ef;--cnc:#eaf1f7;--xlf:#00569a;--kkh:#025fa8}
.sw_ddbl:after,.sw_ddbk:after,.sw_ddw:after,.sw_ddgy:after,.sw_ddgn:after,.sw_st:after,.sw_sth:after,.sw_ste:after,.sw_st2:after,.sw_sth2:after,.sw_plus:after,.sw_minus:after,.sw_tpcg:after,.sw_tpcbl:after,.sw_tpcw:after,.sw_tpcbk:after,.sw_close:after,.sb_pagN:after,.sb_pagP:after,.sw_up:after,.sw_down:after,.b_expandToggle:after,.b_fLogo:after,.b_cm:after,.sw_lpoi:after{position:relative}
.sw_ddbl:after,.sw_ddbk:after,.sw_ddw:after,.sw_ddgy:after,.sw_ddgn:after,.sw_st:after,.sw_sth:after,.sw_ste:after,.sw_st2:after,.sw_sth2:after,.sw_plus:after,.sw_minus:after,.sw_tpcg:after,.sw_tpcbl:after,.sw_tpcw:after,.sw_tpcbk:after,.sw_close:after,.sb_pagN:after,.sb_pagP:after,.sw_up:after,.sw_down:after,.b_expandToggle:after,.b_fLogo:after,.b_cm:after,.sw_lpoi:after{content:url(qrc:///wordhelper/page_arrow.png)}
.sw_ddbl,.sw_ddbk,.sw_ddw,.sw_ddgy,.sw_ddgn,.sw_st,.sw_sth,.sw_ste,.sw_st2,.sw_sth2,.sw_plus,.sw_minus,.sw_tpcg,.sw_tpcbl,.sw_tpcw,.sb_clrhov,.sb_pagN,.sb_pagP,.sw_up,.sw_down,.b_expandToggle,.b_fLogo,.b_cm,.sw_lpoi{display:inline-block;position:relative;overflow:hidden;direction:ltr}
.sw_ddbl:after,.sw_ddbk:after,.sw_ddw:after,.sw_ddgy:after,.sw_ddgn:after,.sw_st:after,.sw_sth:after,.sw_ste:after,.sw_st2:after,.sw_plus:after,.sw_minus:after,.sw_tpcg:after,.sw_tpcbl:after,.sw_tpcw:after,.sw_tpcbk:after,.sb_pagN:after,.sb_pagP:after,.sw_up:after,.sw_down:after,.b_expandToggle:after,.b_fLogo:after,.b_cm:after,.sw_lpoi:after{display:inline-block;transform:scale(.5)}
.sb_pagP,.sb_pagN{height:40px;width:40px}
.shop_page .sb_pagP:hover:after,.shop_page .sb_pagP:active:after,.shop_page .sb_pagP:focus:after,.bf_wrapper .sb_pagP:hover:after,.bf_wrapper .sb_pagP:active:after,.bf_wrapper .sb_pagP:focus:after,.b_fpage .sb_pagP:hover:after,.b_fpage .sb_pagP:active:after,.b_fpage .sb_pagP:focus:after{transform-origin:-514px 0}
.shop_page .sb_pagN:after,.bf_wrapper .sb_pagN:after,.b_fpage .sb_pagN:after{transform-origin:-430px 0}
.shop_page .sb_pagN:hover:after,.shop_page .sb_pagN:active:after,.shop_page .sb_pagN:focus:after,.bf_wrapper .sb_pagN:hover:after,.bf_wrapper .sb_pagN:active:after,.bf_wrapper .sb_pagN:focus:after,.b_fpage .sb_pagN:hover:after,.b_fpage .sb_pagN:active:after,.b_fpage .sb_pagN:focus:after{transform-origin:-514px 0}
@media screen and (forced-colors:active){.sb_pagN:after,.sb_pagP:after{content:""}
li.b_pag a.sb_pagN,li.b_pag a.sb_pagP{width:auto}
li.b_pag a.b_roths{transform:rotate(0deg)}
.b_pag .sw_next,.b_pag .sw_prev{display:block}}
.b_pag .b_roths{transform:rotate(180deg)}
z{a:1}
html,body #b_results .b_no{background-color:var(--rcg)}
label{color:var(--qhp)}
body,.b_promoteText,#b_tween a.ftrH:hover,.b_expando,.b_expando h2,.b_expando h3,.b_expando h4,.b_expando .b_defaultText,.b_active a,.b_active a:visited,.b_active a:hover,#b_results>.b_pag a,#b_results .b_no,#b_content a.cbl:visited,#b_content a.cbl{color:var(--cjk)}
#b_results>.b_pag{background-color:transparent}
#b_results>.b_pag a{color:var(--cjk)}
#b_results>.b_pag a:hover{background-color:var(--xqh)}
#b_results>.b_pag .sb_pagS_bp:hover{background-color:var(--rcg)}
#b_results>.b_pag a.sb_pagP:hover,#b_results>.b_pag a.sb_pagN:hover{background-color:inherit}
#b_results>.b_pag .sb_pagS_bp{color:var(--sjd)}
.b_pag a{border:3px solid transparent}
.b_pag a.sb_bp{border:0;border-bottom:3px solid transparent}
.b_pag .sb_pagS,.b_pag a.sb_pagS_bp{border-color:var(--cjk)}
html,body,h1,h2,h3,h4,h5,h6,p,img,ol,ul,li,form,table,tr,th,td,blockquote{border:0;border-collapse:collapse;border-spacing:0;list-style:none;margin:0;padding:0}
html{overflow-y:scroll}
#b_results>.b_pag{padding:18px 0 40px 20px}
.b_vlist2col ul,.b_gridList ul,.b_float,.b_footer,.b_float_img,.b_pag li,.b_mhdr h2{float:left}
.b_pag a{display:block;min-width:34px;margin-right:10px;text-align:center;height:34px;line-height:34px}
.b_pag a.sb_bp{min-width:40px;margin-right:20px;height:37px;line-height:42px}
.b_pag .b_widePag{margin-right:28px}
.b_pag a.sb_pagN,.b_pag a.sb_pagP{min-width:0;height:30px;width:30px;border:0;margin-top:5px;padding:1px}
.b_pag a.sb_pagN_bp,.b_pag a.sb_pagP_bp{height:40px;width:40px;margin-top:0}
.b_pag .sw_prev,.b_pag .sw_next{margin:2px}
table{width:100%;word-wrap:break-word}
th{text-align:left}
select{padding:0 0 0 11px;height:32px}
:root{--lgutter:160px;--lgutterrev:-160px;--polepadl:160px;--polepadl2:120px;--dtabpadl:160px;--rgutter:80px;--crleft:888px;--bminwidth:1320px}
input,textarea,h4,h5{font:inherit;font-size:100%}
h1,h2,h3{font:13px/1.2em var(--lfd)}
h2{font-size:20px;line-height:28px}
cite{font-style:normal}
th,h2 strong,h3 strong{font-weight:normal}
)CSS"
    R"CSS(a,.b_algoheader a:hover,.b_topbar a:hover,.b_pag a:hover,.cbtn:hover,.cbtn a:hover,.b_hlButton:hover,.ftrB a:hover,.b_algo:hover .b_vList h2 a,.b_algo:first-child:hover .b_vList h2 a,#b_header:hover~#b_content #b_pole~#b_results li:first-child.b_ad li:first-child h2 a,#b_header:hover~#b_content #b_pole~#b_topw li:first-child.b_ad li:first-child h2 a,#b_header:hover~#b_content #b_pole~#b_results li:first-child.b_algo h2 a,#b_header:hover~#b_content #b_topw~#b_results li:first-child.b_algo h2 a,body:not(:hover) #b_content #b_topw~#b_results li:first-child.b_algo h2 a,body:not(:hover) #b_content #b_pole~#b_results li:first-child.b_algo h2 a,#b_results>.b_ans:hover .ent_cnt h2>a,#b_results>.b_ans:hover .sp_requery h2>a,#b_results>.b_ans .b_rich>.b_vList>li:hover h5.b_lBMargin>a{text-decoration:none}
:root{--brdcol:#ddd;--secbrdcol:#ececec;--promtxt:#111;--secpromtxt:#444;--regtxt:#666;--sectxt:#767676;--htmlbk:#fff;--cardsbk:#f5f5f5;--cardsbk2:#f5f5f5;--canvasbk2:#fff;--canvasbk3:#f5f5f5;--tealcol2:#00809d}
input{font:inherit;font-size:100%}
*[data-sbtip]{position:relative}
a{z:1}
*[data-sbtipx]:hover::after{position:absolute;top:40px;left:6px;background-color:#666;content:attr(data-sbtipx);font:13px/18px Arial,Helvetica,sans-serif;white-space:nowrap;color:#fff;padding:10px 15px;transform:translateX(-50%);box-shadow:0 0 0 1px rgba(0,0,0,.06),0 4px 12px 1px rgba(0,0,0,.14);border-radius:var(--nxv);z-index:4}
*[data-sbtipx]:hover::before{position:absolute;bottom:-27px;left:6px;background-color:#666;width:12px;height:12px;content:"";transform:translateX(-50%) rotate(45deg);z-index:6}
#bpage.b_drk .qdef .hd_div strong,.qdef .hd_div strong{color:#000}
@media(hover:hover) and (pointer:fine){.bd_result_full .content .bd_clickable_text:hover{color:#fff;background-color:#04c;text-decoration:none}
.bd_result_full .content .bd_clickable_text:hover .b_alink,.bd_result_full .content .bd_clickable_text:hover strong{color:#fff}}
.de_title,.de_title1,.de_title2{font-size:16px;color:#c00;font-weight:500;padding-top:2px;float:left}
.de_title1{width:40px;margin-bottom:5px}
.de_title2{width:70px;margin-bottom:5px}
.de_li,.de_li1,.de_li2,.sb_li{margin-top:0;font-size:14px;color:#717171;padding-left:0}
.de_li1{width:492px}
.de_li3{padding-left:15px}
.de_li4{padding-bottom:11px}
.hd_div{float:left;margin-right:20px;font-size:22px;font-weight:bold}
.hd_div1{float:left;width:100%;padding-top:14px;padding-bottom:2px}
.df_div{margin-bottom:0;padding-bottom:0;clear:both;overflow:hidden}
.wd_div{float:left;width:100%}
.mm_div{clear:both;padding:0 0 34px 24px}
.df_div1,.df_div2{clear:both;zoom:1}
.df_cr_w,.df_hm_w,.df_hm_w1{margin-bottom:2px;max-width:456px;overflow:hidden}
.df_wb_i,.df_wb_i1{float:left;margin:4px 8px 2px 0}
.df_wb_i{cursor:pointer}
.sc_lf,.hd_if,.sc_df,.gl_fl,.col_fl,.hd_pr,.hd_prUS,.hd_tf,.gra,.infor,.ex_label{float:left}
.col_fl{max-width:462px}
.def_fl{padding-bottom:0;overflow:hidden}
.hd_prUS{color:#000}
.hd_tf{margin-left:5px;width:39px;_margin-top:0}
.hd_tf_lh{line-height:22px}
.sc_df a,.hd_if a{color:#001ba0}
.sc_df a:visited,.hd_if a:visited{color:#600090}
.gl_none{display:none}
.in_tip{margin:0 0 10px 0;padding:10px 0 10px 10px;font-size:13px;background-color:#f9f5dd}
#colid{margin-top:3px}
i{font-style:normal}
#crossid,#homoid,#webid{padding-top:13px}
#crossid .p1-1{font-weight:normal}
.qdef{overflow:hidden}
.qdef .hd_div{float:none;font-size:250%;left:-1px;position:relative;font-weight:500;line-height:100%}
.qdef .hd_div strong{font-weight:500}
.comple,.bil,.val,.se_d,.gra,.infor,.se_def_nu{line-height:22px}
.bil,.val{color:#333}
.li_exs{color:#717171;margin-bottom:11px;font-size:14px;padding-left:20px;display:none;line-height:24px}
.li_ex{margin-bottom:3px;overflow:hidden}
.infor,.gra{color:#c00;font-size:14px}
.hd_div2{float:left;margin-right:20px;font-size:14px;font-weight:bold}
.hw_area2{padding-top:12px;padding-bottom:15px;float:left}
.pos{float:left;font-weight:bold}
.def_row{vertical-align:top}
#authid td:first-child{width:20px;padding-right:10px}
#authid td{padding-right:initial}
.idm_s{float:left}
.dis,.idm_s{font-size:14px;color:#001ba0;font-weight:bold;padding:4px 0 9px 20px}
.se_d{width:20px;float:left}
.se_lis,.idmdef_li{margin-left:20px}
.idmdef_li{clear:both}
.se_d,.def_pa,.idmdef_li{color:#000;font-size:14px}
.idm_ti{color:#fff;font-weight:bold;font-size:12px;background-color:#000;line-height:18px;text-align:center;vertical-align:middle;width:35px}
.infor,.sen_com,.com_sep,.bil,.gra{padding-right:.25em}
.infor,.label{padding-left:.25em}
.sen_com{float:left;font-size:14px;font-weight:bold}
.bil_ex,.val_ex{line-height:24px;color:#717171}
.bil_dis,.val_dis{color:#001ba0;font-weight:bold;font-size:14px;padding-right:.25em;line-height:19px}
.sepr,.wsepr{padding-left:.25em;padding-right:.25em;font-size:16px}
.sepr{color:#001ba0}
.wsepr{color:#737373}
.sensep,.fillink{font-size:14px;color:#001ba0;line-height:22px;float:left}
.fillink:visited{color:#600090}
.filswitch{padding-bottom:11px;font-size:14px;color:#001ba0;line-height:22px;float:left;cursor:pointer}
.sensep{padding:0 .25em}
.filtext{font-size:14px;color:#000;font-weight:bold;line-height:22px;float:left;display:none}
.cate,.src,.diff{float:left;clear:both}
.senDef{padding-top:11px}
.cate{padding-top:2px}
.src{padding:2px 0}
.diff{padding-bottom:7px}
.filter{overflow:hidden;clear:both}
#sde_all,#sc_all,#ss_all,#sd_all{display:none}
#sde_all_te,#sc_all_te,#ss_all_te,#sd_all_te{display:block}
.each_seg{width:100%}
.de_co,.idm_def{overflow:hidden}
.de_seg{margin-top:6px;width:100%;display:none}
.li_pos{clear:both}
.def_pa{line-height:22px}
.pos_lin{width:100%;padding-bottom:7px;overflow:hidden}
.idm_seg{margin:7px 20px 17px 0}
.li_id{border:1px solid #ebebeb;margin:2px 0 20px 20px;display:none;width:510px;clear:both}
.hw_ti{width:100%}
.sh_s{font-size:12px;color:#0072c6;display:block;float:right;border:1px solid #0072c6;padding:5px;margin-top:10px;margin-bottom:9px;cursor:pointer;line-height:12px}
.sh_s:hover{color:#3888cc;border:1px solid #3888cc}
.point{padding:8px;float:left}
.pp{_filter:progid:DXImageTransform.Microsoft.AlphaImageLoader(src="/s/a/point.png");background-repeat:no-repeat;display:block;height:3px;width:3px;_background:none}
.pos_close,.pos_open{background-repeat:no-repeat;display:block;height:18px;width:18px;margin-left:5px;cursor:pointer;float:left}
.pos_open{background-position:-64px 0}
.pos_close{background-position:0 0}
.pos_open:hover{background-position:-85px 0}
.pos_close:hover{background-position:-21px 0}
.hw{float:left}
.bd_clickable_text,.bd_clickable_text:visited{color:inherit;line-height:inherit}
.sen_en .bdsen_unaligned:hover{color:#fff;background-color:#04c}
.posref{padding-left:20px}
#pos_0,#idiom_0{display:block}
.sy_la{font-size:14px;color:#333;float:left;line-height:24px}
.au_ref{font-size:14px;color:#001ba0;line-height:24px;display:block;float:left;padding-left:.25em}
.sim{float:left;padding:.25em}
.qdef .hd_prUS,.qdef .hd_pr{color:#717171;font-size:14px}
.qdef .pos{width:35px;font-size:93%;background-color:#737373;color:#fff;line-height:18px;vertical-align:middle;text-align:center}
.qdef .pos1{margin-top:2px}
.qdef .web{background-color:#333}
.qdef ul{padding-top:10px}
.qdef li{padding-top:4px;font-weight:bold}
.qdef .def{padding-left:15px;line-height:20px;vertical-align:top;font-size:14px;width:90%}
.qdef .def a{color:#000}
.qdef .def a:hover{color:#04c}
.qdef .hd_div1 .p2-1{font-weight:bold;color:#717171}
.qdef .hd_div1{color:#717171;padding-top:9px}
.qdef:after{clear:both}
.qdef .hd_if a{margin:0 6px 0 0;font-size:14px}
.qdef div.simg,.qdef div.simgmore{margin-top:10px}
.qdef .simg{left:1px}
.qdef df_div{margin-top:60px}
.qdef .hd_tf_lh{line-height:19px;padding-top:3px}
.qdef .wd_div{margin-top:10px}
.qdef .df_div{padding-top:10px}
.qdef .hd_area{float:none;overflow:hidden;margin-bottom:0}
.qdef a:active{background-color:transparent}
.qdef h1{font-size:100%}
.content h2{font-size:100%}
a{text-decoration:none}
)CSS"
    R"CSS(.pp{background-image:url(qrc:///wordhelper/bullet.png)}
.pos_close,.pos_open{background-image:url(qrc:///wordhelper/arrow_border.png)}
BODY{color:#000;line-height:normal;font-family:Arial,Arial,Helvetica,Sans-Serif;font-size:small;font-style:normal;font-variant:normal;font-weight:normal;min-width:987px;margin:0}
.def{color:#333}
.content{max-width:987px}
.contentPadding{padding:41px 0 0 160px}
body:has(>.bd_result_full){display:flex;flex-direction:column;min-height:100vh}
.bd_result_full{flex:1 0 auto}
.hd_area{float:left;width:100%;margin-bottom:14px}
.rs_area{WIDTH:100%;FLOAT:left}
.lf_area{float:left;width:532px}
.sidebar{PADDING-BOTTOM:0;MARGIN:42px -271px 0 50px;WIDTH:240px;WORD-WRAP:break-word;FLOAT:left}
.hd_p1_1,.p1-2{font-size:13px;color:#717171}
.hd_p1_1{_font-family:Lucida Sans Unicode,sans-serif;float:left;margin-top:4px}
.p1-1{font-size:14px;line-height:22px;color:#333;font-weight:bold}
.p1-3,.p1-3:visited,.p1-3:hover,.p1-3-1,.p1-3-1:hover,a.p1-3-1:visited{font-size:13px;text-decoration:none}
.p1-3,.p1-3:visited,.p1-3:hover{color:#737373}
.p1-4{font-size:14px;color:#001ba0;line-height:24px}
.p1-5,.p1-5-1-blk,.p1-5-1-none{font-size:13px;color:#001ba0;margin-top:2px}
.p1-5-1-blk{float:left;display:block}
.p1-5-1-none{float:left;display:none}
.sen_en>span,.p1-7,.p1-7:visited,.p1-7:active,.p1-7:hover,.p1-8,.p1-8:visited,p1-8:active,.p1-8:hover,.p1-9,.p1-9:visited,p1-9:active,.p1-9:hover{font-size:14px;text-decoration:none;outline:medium none}
.p1-7,.p1-7:visited,.p1-7:active,.p1-7:hover{line-height:20px;color:#c00;font-weight:normal}
.p1-8,.p1-8:visited,p1-8:active,.p1-8:hover{line-height:21px;color:#000}
.p1-9,.p1-9:visited,p1-9:active,.p1-9:hover{line-height:23px;color:#717171}
.p1-12{font-size:14px;color:#000;line-height:22px}
.p1-12:hover{color:#001ba0}
.aud,.aud_f,.bigaud,.bigaud_f,.ktv,.ktv_f,.clsktv,.rtdef,.rtdef_f,.clp,.clp_f,.ilist,.ilist1,.bigktv,.bigktv_f,.fil_c,.fil_o{background-repeat:no-repeat}
.bigaud,.bigaud_f{height:19px;width:19px;cursor:pointer}
.fil_o,.fil_c,.clp,.clp_f{height:16px;width:16px;margin-right:7px;margin-top:1px;float:left}
.fil_o,.fil_c{margin-top:4px;cursor:pointer}
#confil,#filhide{display:none}
#filhide,#filshow{overflow:hidden;clear:both}
.bigaud{background-position:-358px 0;display:block}
.fil_o,.clp{background-position:-280px 0}
.fil_c,.clp_f{background-position:-299px 0}
.sentLoad{position:absolute;display:none}
.aud,.aud_f,.bigaud,.bigaud_f,.ktv,.ktv_f,.clsktv,.rtdef,.rtdef_f,.clp,.clp_f,.ilist,.ilist1,.bigktv,.bigktv_f,.fil_c,.fil_o{background-image:url(qrc:///wordhelper/phonetic.png)}
.sa_video,.vt_vp,.vt_vph,.sa_cpoc{position:absolute}
.sa_cpoc{-moz-border-bottom-colors:0;-moz-border-image:0;-moz-border-left-colors:0;-moz-border-right-colors:0;-moz-border-top-colors:0;border-color:#e6e6e6 #e6e6e6 #d9d9d9;border-style:solid;border-width:1px;display:none;padding:5px;width:100%;z-index:1004}
.se_div{margin-top:10px;padding-bottom:0;overflow:hidden}
.se_li{list-style-type:none;padding-top:0;padding-left:0;clear:both}
.se_li1{margin-bottom:5px;margin-left:0;padding-left:0;overflow:hidden;float:left;max-width:508px}
.se_n_d{float:left;width:24px;padding-top:3px}
.sen_en,.sen_cn,.sen_ime{width:100%;font-size:14px;padding-left:0;margin-left:0}
.sen_en{line-height:14px;margin-bottom:2px;color:#000}
.sen_cn{line-height:22px;margin-bottom:2px;color:#717171}
.sen_ime{line-height:17.5px;color:#717171;margin-bottom:2px}
.sen_li{margin:5px 0 2px 0;width:100%}
.sen_con{color:#333;padding:2px 0;font-size:14px;line-height:22px}
.sen_con strong{color:#c00}
.sen_count{font-size:14px}
.sen_count a{color:#737373}
.sen_count a:hover{color:#04c}
.sen_count a:visited{color:#639}
.senDefLink{overflow:hidden}
.tb_div{color:#36b;padding-top:0;z-index:0;border-bottom:#ccc solid 1px;overflow:hidden;height:100%}
.tbs_b{font-size:14px;z-index:1;color:#000;float:left;height:100%;line-height:24px;clear:both;padding-right:5px}
.tb_a,.tb_a:visited,.tb_a:active,.tb_b,.tb_b:visited,.tb_b:active{font-size:14px;margin:0 34px 0 0;padding:0 8px;outline:0;z-index:1;display:block;float:left;height:100%;line-height:22px;position:relative;color:#000}
.tb_a,.tb_a:visited,.tb_a:active{color:#333;font-weight:bold;border-bottom:#0072c6 solid 3px}
.tb_b:hover{color:#000;border-bottom:#ccc solid 3px}
.tb_a:hover,.tb_b:hover{text-decoration:none}
.tg_open,.tg_close{float:right;width:12px;height:8px;cursor:pointer;background-repeat:no-repeat;position:relative;bottom:-10px}
.tg_open{background-position:-45px 0}
.tg_open,.tg_close{background-image:url(qrc:///wordhelper/arrow.png)}
#sentenceSeg .sen_li{display:inline-block;padding-right:10px;line-height:19px;vertical-align:middle;margin:0 0 10px 0;width:auto}
#sentenceSeg .mm_div{margin-bottom:10px;line-height:19px;vertical-align:middle;padding:0;display:inline-block}
.contentPadding .b_pag{float:left;padding:20px 0 40px 20px;background-color:transparent;width:100%}
.contentPadding .b_pag a{color:#666}
.sb_pagN_bp:after{transform-origin:-430px 0}
.b_pag a.b_roths{transform:rotate(180deg)}
.b_dark .b_pag .sb_pagS{border-top:0;border-right:0;border-left:0;border-bottom:3px solid #a2b7f4;color:#faf9f8}
.b_dark .contentPadding .b_pag a{color:#d2d0ce}
html{--ctm:#f3f9fe;--dbj:#ecf5fe;--dpy:#f9fcff;--vdl:#f3f9fe;--flh:#ecf5fe;--jgm:#e6f2fe;--mbk:#f3f9fe;--hvx:#e3ecf3;--rsg:#eaf1f7;--hbd:#0b497f;--mkf:#f7f7f7;--rwg:#e3ecf3;--jhw:#dce6ef;--pyy:#e1f0fd;--cjn:#f5f5f5;--ggn:#ebebeb;--vys:#e3ecf3;--yxp:#dce6ef;--nbn:#eaf1f7;--mvn:rgba(255,255,255,0);--whw:#f3f9fe;--qvy:#f3f9fe;--zfy:#ecf5fe;--rcz:#f9fcff;--fnr:rgba(243,249,254,0);--mgq:#d5eafd;--tps:#cfe7fc;--qgj:#dbedfd;--cnn:rgba(0,0,0,.92);--prx:rgba(0,0,0,.84);--hvm:#000;--vyh:#d5eafd;--kky:#cfe7fc;--fks:#dbedfd;--jhy:#0b497f;--bqd:#025fa8;--hmd:#3c51b4;--bmc:#0b497f;--khb:rgba(248,244,241,.85);--trn:#e3ecf3;--vnq:#dce6ef;--xyj:#cedce8;--wnd:#e3ecf3;--cqv:#dce6ef;--dwm:#cedce8;--vrg:#00569a;--kst:#025fa8;--rys:#0b497f;--btx:#000;--jdx:#f8f4f1;--dtr:#cedce8;--yqk:#0b497f;--bdz:#00569a;--wjd:#00569a}
body,.b_promoteText,#b_tween a.ftrH:hover,.b_expando,.b_expando h2,.b_expando h3,.b_expando h4,.b_expando .b_defaultText,.b_active a,.b_active a:visited,.b_active a:hover,#b_results>.b_pag a,#b_results .b_no,#b_content a.cbl:visited,#b_content a.cbl{color:var(--qhp)}
#b_results,#b_results .b_defaultText,#b_results>.b_pag a:hover,#b_tween .b_selected,#b_tween a.ftrH.b_selected,#b_tween a.ftrH.b_selected:hover,#b_tween .b_toggle:hover,#b_tween .b_highlighted,#hlcchcxmn label{color:#71777d}
:root{--brdcol:#ddd;--secbrdcol:#ececec;--promtxt:#111;--secpromtxt:#444;--regtxt:#666;--sectxt:#767676;--htmlbk:#fff;--cardsbk:#f5f5f5;--cardsbk2:#f5f5f5;--canvasbk2:#fff;--canvasbk3:b-lighterGray;--tealcol2:#00809d})CSS";

// 受控交互脚本：复现必应内容块的换页、释义切换、折叠/展开与音标播放。
// 例句筛选控件（#filter/#filshow/#filhide）已在解析阶段丢弃，这里不再处理筛选交互。
// 不发起任何网络请求，外部跳转由宿主 Web 视图拦截。
const char* const kInteractionScript = R"JS(
(function(){
  function qsa(sel,root){return Array.prototype.slice.call((root||document).querySelectorAll(sel));}
  function byId(id){return document.getElementById(id);}
  // 按事件类型记录绑定状态，否则同一元素只能绑定第一个事件（如 mousedown 会挤掉 click）
  function on(el,ev,fn){if(!el)return;var key='__lwwbBound_'+ev;if(el[key])return;el[key]=true;el.addEventListener(ev,fn);}
  function setDisplay(el,v){if(el&&el.style.display!==v)el.style.display=v;}
  function setClass(el,v){if(el&&el.className!==v)el.className=v;}

  function playAudio(el,ev){
    ev.preventDefault();ev.stopPropagation();
    var src=el.getAttribute('data-lwwb-audio');
    if(!src)return;
    try{if(window.__lwwbAudio){window.__lwwbAudio.pause();}
        var a=new Audio(src);window.__lwwbAudio=a;a.play().catch(function(){});}catch(e){}
  }

  var tabGroups=[
    [['authtabid','authid'],['crosstabid','crossid'],['homotabid','homoid'],['webtabid','webid']],
    [['coltabid','colid'],['synotabid','synoid'],['antotabid','antoid']]
  ];
  function switchTab(group,tabId){
    group.forEach(function(pair){
      var tab=byId(pair[0]),panel=byId(pair[1]);
      if(panel)panel.style.display=(pair[0]===tabId)?'block':'none';
      if(tab){tab.className=(pair[0]===tabId)?'tb_a linkBtn':'tb_b linkBtn';}
    });
  }
  function bindTabs(){
    tabGroups.forEach(function(group){
      group.forEach(function(pair){
        var tab=byId(pair[0]);
        ['mousedown','click'].forEach(function(ev){on(tab,ev,function(e){e.preventDefault();e.stopPropagation();switchTab(group,pair[0]);});});
      });
    });
  }

  function bindToggle(btnId,targetId,openClass,closeClass){
    var btn=byId(btnId);
    on(btn,'click',function(e){
      e.preventDefault();e.stopPropagation();
      var target=byId(targetId);if(!target)return;
      var hidden=(target.style.display==='none');
      target.style.display=hidden?'block':'none';
      if(btn.className.indexOf(closeClass)>=0)btn.className=openClass;else btn.className=closeClass;
    });
  }

  function bindShowMore(){
    var box=byId('df_wbi');
    on(box,'click',function(e){
      e.preventDefault();e.stopPropagation();
      var icon=byId('id_clsp_web_Icon'),target=byId('id_clsp_web');
      var more=byId('id_clsp_web_More'),less=byId('id_clsp_web_Less');
      // 样例中 sf="1" 在 #id_clsp_web_Icon 上，表示更多释义尚未展开
      var collapsed=icon ? icon.getAttribute('sf')==='1'
                         : (target ? target.className.indexOf('gl_none')>=0 : false);
      if(target)target.style.display=collapsed?'block':'none';
      if(icon){icon.setAttribute('sf',collapsed?'0':'1');icon.className=collapsed?'clp':'clp_f';}
      if(more)more.className=collapsed?'p1-5-1-none b_alink':'p1-5-1-blk b_alink';
      if(less)less.className=collapsed?'p1-5-1-blk b_alink':'p1-5-1-none b_alink';
    });
  }

  function bindShowExamples(){
    var ex=byId('ex_id');
    on(ex,'click',function(e){
      e.preventDefault();e.stopPropagation();
      var shown=ex.getAttribute('data-shown')==='1';
      ex.setAttribute('data-shown',shown?'0':'1');
      ex.textContent=shown?(ex.getAttribute('data-sexamples')||'Show examples'):(ex.getAttribute('data-hexamples')||'Hide examples');
      // 样例中例句块为 .li_exs[name="exam_n"]，默认由样式隐藏
      qsa('.li_exs[name="exam_n"],#newLeId .li_exs').forEach(function(el){el.style.display=shown?'none':'block';});
    });
  }

  function bindPosFold(){
    qsa('.pos_open,.pos_close').forEach(function(el){
      on(el,'click',function(e){
        e.preventDefault();e.stopPropagation();
        var target=byId(el.getAttribute('data-posid'));
        if(!target)return;
        var hidden=(target.style.display==='none');
        target.style.display=hidden?'block':'none';
        el.className=hidden?'pos_open linkBtn':'pos_close linkBtn';
      });
    });
  }

  // 仅对缓存中已有的例句分页做本地切换；不向远端请求下一页数据。
  function bindPagination(){
    var seg=byId('sentenceSeg');
    if(!seg)return;
    // 兼容旧缓存：把第一页直接子节点 .se_li 收进 offset=0 的页容器
    if(!qsa('.lwwb-sen-page[data-page-offset="0"]',seg).length){
      var first=document.createElement('div');
      first.className='lwwb-sen-page';
      first.setAttribute('data-page-offset','0');
      var children=Array.prototype.slice.call(seg.children).filter(function(el){
        return el.className&&(' '+el.className+' ').indexOf(' se_li ')>=0;
      });
      if(children.length){
        children.forEach(function(el){first.appendChild(el);});
        seg.insertBefore(first,seg.firstChild);
      }
    }
    // 必应首页按钮原来没有 data-offset，补上 0 以便点击返回首页
    qsa('.b_pag a.sb_pagS').forEach(function(a){
      if(!a.hasAttribute('data-offset'))a.setAttribute('data-offset','0');
    });

    function pageOffsets(){
      return qsa('.lwwb-sen-page',seg).map(function(el){
        return parseInt(el.getAttribute('data-page-offset'),10)||0;
      }).sort(function(a,b){return a-b;});
    }
    function showOffset(offset){
      var list=pageOffsets();
      if(!list.length)return;
      // 目标页未缓存时落到最近一页，避免点击后例句区变空白
      var target=list[0];
      for(var i=0;i<list.length;++i){if(list[i]<=offset)target=list[i];}
      qsa('.lwwb-sen-page',seg).forEach(function(el){
        var p=parseInt(el.getAttribute('data-page-offset'),10)||0;
        setDisplay(el,p===target?'block':'none');
      });
      // 必应每页都从 1. 重新编号，这里按 offset 连续编号
      qsa('.lwwb-sen-page[data-page-offset="'+target+'"] .se_li',seg).forEach(function(item,idx){
        var n=item.querySelector('.se_n_d');
        var num=(target+idx+1)+'.';
        if(n&&n.textContent!==num)n.textContent=num;
      });
      // 无缓存的页码按钮隐藏，避免出现点击无响应的死按钮
      qsa('.b_pag a[data-offset]').forEach(function(a){
        var off=parseInt(a.getAttribute('data-offset'),10)||0;
        var show=list.indexOf(off)>=0;
        setDisplay(a,show?'':'none');
        setDisplay(a.parentNode,show?'':'none');
        setClass(a,off===target?'sb_pagS b_fpage':'b_primtxt b_primtxt_web linkBtn');
      });
      var next=byId('next_link');
      if(next){
        var nextOffset=null;
        for(var j=0;j<list.length;++j){if(list[j]>target){nextOffset=list[j];break;}}
        setDisplay(next,nextOffset===null?'none':'');
        setDisplay(next.parentNode,nextOffset===null?'none':'');
        if(nextOffset!==null)next.setAttribute('data-nextoffset',String(nextOffset));
      }
    }
    qsa('.b_pag a[data-offset]').forEach(function(a){
      function handle(e){e.preventDefault();e.stopPropagation();showOffset(parseInt(a.getAttribute('data-offset'),10)||0);}
      on(a,'mousedown',handle);
      on(a,'click',handle);
    });
    var next=byId('next_link');
    if(next){
      // 下一页按钮只绑 click：showOffset 会更新 data-nextoffset，
      // 若同时绑 mousedown，一次真实点击会前进两页。
      on(next,'click',function(e){
        e.preventDefault();e.stopPropagation();
        showOffset(parseInt(next.getAttribute('data-nextoffset'),10)||0);
      });
    }
    showOffset(0);
  }

  function init(){
    qsa('[data-lwwb-audio]').forEach(function(el){
      ['mousedown','click'].forEach(function(ev){on(el,ev,function(e){playAudio(el,e);});});
    });
    bindTabs();
    bindToggle('tgdef','defid','tg_open','tg_close');
    bindToggle('tgdef_sen','sentenceCon','tg_open','tg_close');
    bindToggle('tgsb','thesaurusesid','tg_open','tg_close');
    bindShowMore();
    bindShowExamples();
    bindPosFold();
    bindPagination();
  }
  // 页面内容由宿主一次性注入，不会动态替换；不再使用 MutationObserver 自动重绑，
  // 避免 init 中的 DOM 调整（如续编例句序号）触发观察器造成无限回调。
  if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',init);else init();
})();
)JS";

}  // namespace

const char* dictionaryStyleCss() {
    return kStyleCss;
}

const char* dictionaryInteractionScript() {
    return kInteractionScript;
}

}  // namespace WordHelper
