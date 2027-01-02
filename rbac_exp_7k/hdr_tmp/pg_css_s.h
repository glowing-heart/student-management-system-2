#pragma once

inline const char* appStylesheet() {
    return R"CSS(
*{box-sizing:border-box;margin:0;padding:0}
body{font-family:"Microsoft YaHei","PingFang SC",system-ui,sans-serif;background:#eef2f6;color:#22303c;font-size:14px}
.sidebar{position:fixed;left:0;top:0;bottom:0;width:216px;background:#26374a;overflow-y:auto;z-index:10}
.brand{height:60px;display:flex;align-items:center;padding:0 18px;color:#fff;font-size:16px;font-weight:700;border-bottom:1px solid #33475d}
.sidebar a{display:flex;align-items:center;gap:8px;padding:10px 18px;color:#c9d6e2;text-decoration:none;border-left:3px solid transparent;font-size:13px}
.sidebar a:hover{background:#1f2d3d;color:#fff}
.sidebar a.on{background:#16232f;color:#fff;border-left-color:#17a2a2;font-weight:600}
.main{margin-left:216px;min-height:100vh;display:flex;flex-direction:column}
.topbar{height:60px;background:#fff;border-bottom:1px solid #dde5ec;display:flex;align-items:center;justify-content:space-between;padding:0 20px;gap:12px}
.content{padding:20px;flex:1}
.card{background:#fff;border-radius:12px;padding:22px;box-shadow:0 1px 6px rgba(20,40,60,.07);margin-bottom:16px}
.cards{display:grid;grid-template-columns:repeat(4,1fr);gap:16px;margin-top:16px}
.stat{background:#fff;border:1px solid #e6edf3;border-radius:10px;text-align:center;padding:20px 10px;display:block;text-decoration:none;color:inherit}
.stat:hover{border-color:#17a2a2;box-shadow:0 6px 18px rgba(18,128,122,.14)}
.stat .n{font-size:30px;font-weight:700;color:#12807a}
.stat .t{color:#6b7c8c;margin-top:6px;font-size:13px}
.btn{display:inline-block;padding:7px 14px;border-radius:6px;background:#12807a;color:#fff;text-decoration:none;border:none;cursor:pointer;font-size:13px}
.btn.gray{background:#64748b}.btn.red{background:#d9534f}.btn.sm{padding:4px 9px;font-size:12px}
table{width:100%;border-collapse:collapse;margin-top:10px}
th,td{padding:10px 12px;text-align:left;border-bottom:1px solid #eef2f6}
th{background:#f7fafc;color:#44586a;font-size:13px}
.err{background:#fdecea;color:#c9302c;padding:9px 12px;border-radius:6px;margin-bottom:14px}
.tip{background:#f3f9f9;border-left:3px solid #17a2a2;padding:10px 14px;color:#5b6b7b;border-radius:4px;margin-bottom:14px}
.badge-due{display:inline-block;padding:2px 7px;border-radius:4px;font-size:11px;margin-left:6px;color:#fff}
.due-over{background:#d9534f}.due-today{background:#e67e22}.due-soon{background:#12807a}
.pager{display:flex;gap:8px;justify-content:flex-end;margin-top:14px;align-items:center}
.footer{padding:14px 20px;color:#8a9aa8;font-size:12px;text-align:center}

)CSS";
}
