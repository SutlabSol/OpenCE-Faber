/*
WIN32_WEBVIEW.C

Embedded Microsoft Edge WebView2 child overlay for the FaberCE Xbox 360-style
in-game Guide Blade (HaloStats.cc Service Records, Leaderboards, Challenges,
Events, Comms). Uses WebView2Loader.dll loaded dynamically so WebView2 runs
out-of-process with near-zero impact on FaberCE's 32-bit address space and
degrades cleanly to external browser launch if the runtime is unavailable.
*/

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <WebView2.h>
#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef HRESULT(STDAPICALLTYPE *PFN_CreateCoreWebView2EnvironmentWithOptions)(
	PCWSTR browserExecutableFolder,
	PCWSTR userDataFolder,
	ICoreWebView2EnvironmentOptions *environmentOptions,
	ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *environmentCreatedHandler);

static HMODULE s_loader_mod = NULL;
static PFN_CreateCoreWebView2EnvironmentWithOptions s_fn_create_env = NULL;
static int s_loader_checked = 0;
static int s_com_init_done = 0;

static SDL_Window *s_sdl_window = NULL;
static HWND s_game_hwnd = NULL;
static ICoreWebView2Environment *s_env = NULL;
static ICoreWebView2Controller *s_ctrl = NULL;
static ICoreWebView2 *s_webview = NULL;

static int s_env_creating = 0;
static int s_ctrl_creating = 0;
static int s_init_failed = 0;
static int s_open = 0;
static int s_visible = 0;
static int s_loading = 0;
static int s_close_requested = 0;

static RECT s_pending_rect = { 0, 0, 800, 560 };
static char s_pending_url[1024] = "";
static char s_current_url[1024] = "";
static unsigned long s_accent_argb = 0xFF2896FFUL;
static unsigned long s_panel_argb = 0xD80A2649UL;
static unsigned long s_panel_bot_argb = 0xEB050D1CUL;

static int guid_eq(REFIID a, REFIID b)
{
	return a && b && memcmp(a, b, sizeof(GUID)) == 0;
}

static const GUID k_IID_IUnknown = {
	0x00000000, 0x0000, 0x0000, { 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 }
};

/* ---------- Simple Static COM Event/Completion Handlers ---------- */

typedef struct
{
	const ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandlerVtbl *lpVtbl;
	ULONG ref;
} wv_env_handler;

typedef struct
{
	const ICoreWebView2CreateCoreWebView2ControllerCompletedHandlerVtbl *lpVtbl;
	ULONG ref;
} wv_ctrl_handler;

typedef struct
{
	const ICoreWebView2AcceleratorKeyPressedEventHandlerVtbl *lpVtbl;
	ULONG ref;
} wv_accel_handler;

typedef struct
{
	const ICoreWebView2WebMessageReceivedEventHandlerVtbl *lpVtbl;
	ULONG ref;
} wv_msg_handler;

typedef struct
{
	const ICoreWebView2NavigationStartingEventHandlerVtbl *lpVtbl;
	ULONG ref;
} wv_nav_start_handler;

typedef struct
{
	const ICoreWebView2NavigationCompletedEventHandlerVtbl *lpVtbl;
	ULONG ref;
} wv_nav_done_handler;

static HRESULT wv_qi_check(void *This, REFIID riid, REFIID expected, void **ppv)
{
	if (!ppv)
		return E_POINTER;
	*ppv = NULL;
	if (guid_eq(riid, &k_IID_IUnknown) || guid_eq(riid, expected))
	{
		*ppv = This;
		((IUnknown *)This)->lpVtbl->AddRef((IUnknown *)This);
		return S_OK;
	}
	return E_NOINTERFACE;
}

static HRESULT STDMETHODCALLTYPE wv_env_qi(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *This, REFIID riid, void **ppv)
{
	return wv_qi_check(This, riid, &IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, ppv);
}

static HRESULT STDMETHODCALLTYPE wv_ctrl_qi(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *This, REFIID riid, void **ppv)
{
	return wv_qi_check(This, riid, &IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, ppv);
}

static HRESULT STDMETHODCALLTYPE wv_accel_qi(ICoreWebView2AcceleratorKeyPressedEventHandler *This, REFIID riid, void **ppv)
{
	return wv_qi_check(This, riid, &IID_ICoreWebView2AcceleratorKeyPressedEventHandler, ppv);
}

static HRESULT STDMETHODCALLTYPE wv_msg_qi(ICoreWebView2WebMessageReceivedEventHandler *This, REFIID riid, void **ppv)
{
	return wv_qi_check(This, riid, &IID_ICoreWebView2WebMessageReceivedEventHandler, ppv);
}

static HRESULT STDMETHODCALLTYPE wv_nav_start_qi(ICoreWebView2NavigationStartingEventHandler *This, REFIID riid, void **ppv)
{
	return wv_qi_check(This, riid, &IID_ICoreWebView2NavigationStartingEventHandler, ppv);
}

static HRESULT STDMETHODCALLTYPE wv_nav_done_qi(ICoreWebView2NavigationCompletedEventHandler *This, REFIID riid, void **ppv)
{
	return wv_qi_check(This, riid, &IID_ICoreWebView2NavigationCompletedEventHandler, ppv);
}

static ULONG STDMETHODCALLTYPE wv_unk_addref(void *This)
{
	(void)This;
	return 2;
}

static ULONG STDMETHODCALLTYPE wv_unk_release(void *This)
{
	(void)This;
	return 1;
}

static int ensure_loader(void)
{
	char mod_path[MAX_PATH];
	char dll_path[MAX_PATH];
	char *slash;

	if (s_loader_checked)
		return (s_fn_create_env != NULL) ? 1 : 0;
	s_loader_checked = 1;

	if (GetModuleFileNameA(NULL, mod_path, sizeof(mod_path)) > 0)
	{
		slash = strrchr(mod_path, '\\');
		if (slash)
		{
			slash[1] = '\0';
			snprintf(dll_path, sizeof(dll_path), "%sWebView2Loader.dll", mod_path);
			s_loader_mod = LoadLibraryA(dll_path);
		}
	}
	if (!s_loader_mod)
		s_loader_mod = LoadLibraryA("WebView2Loader.dll");
	if (!s_loader_mod)
		return 0;

	s_fn_create_env = (PFN_CreateCoreWebView2EnvironmentWithOptions)
		GetProcAddress(s_loader_mod, "CreateCoreWebView2EnvironmentWithOptions");
	if (!s_fn_create_env)
		return 0;

	if (!s_com_init_done)
	{
		HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
		if (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE)
			s_com_init_done = 1;
	}
	return 1;
}

static void to_wide(const char *utf8, wchar_t *out, int cap)
{
	if (!out || cap <= 0)
		return;
	if (!utf8 || !utf8[0])
	{
		out[0] = 0;
		return;
	}
	if (MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, cap) <= 0)
		out[0] = 0;
}

static int is_halostats_url(const char *u)
{
	return u && !strncmp(u, "https://halostats.cc", 20);
}

static void js_escape_url(const char *src, char *dst, size_t cap)
{
	size_t s = 0, d = 0;

	if (!dst || cap == 0)
		return;
	if (src)
	{
		while (src[s] && d + 3 < cap)
		{
			char c = src[s++];
			if (c == '\\' || c == '\'' || c == '"')
				dst[d++] = '\\';
			if ((unsigned char)c >= 32)
				dst[d++] = c;
		}
	}
	dst[d] = '\0';
}

static void build_guide_script(wchar_t *out, size_t wcap)
{
	char script[6144];
	unsigned long acc = s_accent_argb & 0xFFFFFFUL;
	unsigned long pan = s_panel_argb & 0xFFFFFFUL;
	unsigned long bot = s_panel_bot_argb & 0xFFFFFFUL;

	snprintf(script, sizeof(script),
		"(function(){"
		"document.documentElement.style.setProperty('--faber-accent','#%06lX');"
		"document.documentElement.style.setProperty('--faber-panel','#%06lX');"
		"document.documentElement.style.setProperty('--faber-bot','#%06lX');"
		"if(!window.__faberGuideHooked){"
		"  window.__faberGuideHooked=true;"
		"  var st=document.createElement('style');"
		"  st.id='faber-ce-guide-style';"
		"  st.textContent='"
		":root{--accent:#%06lX;--faber-accent:#%06lX;--faber-panel:#%06lX;--faber-bot:#%06lX;}"
		"html,body{background:linear-gradient(180deg,#050E1E 0%%,#030914 100%%) !important;scrollbar-width:thin;scrollbar-color:var(--faber-accent) rgba(4,12,24,0.92);}"
		"::-webkit-scrollbar{width:8px;height:8px;}"
		"::-webkit-scrollbar-track{background:rgba(4,12,24,0.92);}"
		"::-webkit-scrollbar-thumb{background:var(--faber-accent);border:1px solid rgba(255,255,255,0.28);}"
		".site-header{position:sticky;top:0;background:rgba(5,16,34,0.97) !important;backdrop-filter:blur(8px);border-bottom:2px solid var(--faber-accent) !important;}"
		".site-footer,.bg-halo{display:none !important;}"
		".panel,.card{background:linear-gradient(180deg,rgba(10,38,73,0.94) 0%%,rgba(5,13,28,0.96) 100%%) !important;border:1px solid #2896FF !important;border-radius:3px !important;box-shadow:inset 0 0 12px rgba(40,150,255,0.16),0 0 14px rgba(0,0,0,0.6) !important;}"
		".nav-link,.sr-tab,.btn-connect,button,select,input[type=\"button\"],input[type=\"submit\"]{background:linear-gradient(180deg,#0D315C 0%%,#05172E 100%%) !important;border:1px solid #2896FF !important;border-radius:2px !important;color:#E8F4FF !important;}"
		".nav-link:hover,.sr-tab:hover,.btn-connect:hover,button:hover,.nav-link.active,.sr-tab.active{background:linear-gradient(180deg,#185291 0%%,#0A294E 100%%) !important;border-color:#56C0FF !important;color:#FFFFFF !important;box-shadow:0 0 8px rgba(86,192,255,0.45) !important;}"
		"';"
		"  (document.head||document.documentElement).appendChild(st);"
		"  document.addEventListener('keydown',function(ev){"
		"    if(ev.key==='Escape'||ev.key==='F9'){"
		"      ev.preventDefault();"
		"      if(window.chrome&&window.chrome.webview)window.chrome.webview.postMessage('close');"
		"    }"
		"  },true);"
		"}"
		"window.__faberRoute=function(targetUrl){"
		"  try{"
		"    if(window.__faberRouteIv){clearInterval(window.__faberRouteIv);window.__faberRouteIv=0;}"
		"    var u=new URL(targetUrl||location.href,location.origin);"
		"    var sp=u.searchParams;"
		"    var v=sp.get('view')||sp.get('tab');"
		"    var pl=sp.get('player');"
		"    var pid=sp.get('id');"
		"    var norm=v?((v==='leaderboards'||v==='firefight')?'directory':v):'';"
		"    if(typeof window.__halostatsRoute==='function'){"
		"      window.__halostatsRoute({view:norm,player:pl,id:pid});"
		"      return;"
		"    }"
		"    var secMap={directory:'viewDirectory',challenges:'viewChallenges',events:'viewEvents',comms:'viewComms',faberce:'viewFaberCE',philosophy:'viewPhilosophy'};"
		"    var tries=0,submitted=false;"
		"    window.__faberRouteIv=setInterval(function(){"
		"      tries++;"
		"      if(norm){"
		"        var btn=document.querySelector('.nav-link[data-view=\"'+norm+'\"]');"
		"        var sec=document.getElementById(secMap[norm]||'viewDirectory');"
		"        if(btn)btn.click();"
		"        if(sec&&!sec.classList.contains('hidden')&&(!btn||btn.classList.contains('active'))){clearInterval(window.__faberRouteIv);window.__faberRouteIv=0;return;}"
		"      }else if(pl||pid){"
		"        var rows=document.querySelectorAll('tr[data-player-id],tr[data-pid]');"
		"        var wantPid=pid?pid.toUpperCase():'';"
		"        var wantPl=pl?pl.toLowerCase():'';"
		"        for(var i=0;i<rows.length;i++){"
		"          var rpid=(rows[i].getAttribute('data-player-id')||rows[i].getAttribute('data-pid')||'').toUpperCase();"
		"          var rtxt=(rows[i].textContent||'').toLowerCase();"
		"          if((wantPid&&rpid===wantPid)||(wantPl&&rtxt.indexOf(wantPl)!==-1)){"
		"            rows[i].click();"
		"            var rec=document.getElementById('viewRecord');"
		"            if(rec&&!rec.classList.contains('hidden')){clearInterval(window.__faberRouteIv);window.__faberRouteIv=0;return;}"
		"          }"
		"        }"
		"        if(!submitted&&tries>=12){"
		"          var inp=document.getElementById('playerSearchInput');"
		"          var frm=document.getElementById('playerSearchForm');"
		"          if(inp&&frm){inp.value=pl||pid;frm.dispatchEvent(new Event('submit',{bubbles:true,cancelable:true}));submitted=true;}"
		"        }"
		"      }else{clearInterval(window.__faberRouteIv);window.__faberRouteIv=0;return;}"
		"      if(tries>=50){clearInterval(window.__faberRouteIv);window.__faberRouteIv=0;}"
		"    },80);"
		"  }catch(e){}"
		"};"
		"if(document.readyState==='loading')document.addEventListener('DOMContentLoaded',function(){window.__faberRoute();});"
		"else window.__faberRoute();"
		"})();",
		acc, pan, bot, acc, acc, pan, bot);

	to_wide(script, out, (int)wcap);
}

static void apply_clip_children(HWND hwnd, int enable)
{
	LONG_PTR style;
	if (!hwnd)
		return;
	style = GetWindowLongPtr(hwnd, GWL_STYLE);
	if (enable)
	{
		if (!(style & WS_CLIPCHILDREN))
			SetWindowLongPtr(hwnd, GWL_STYLE, style | WS_CLIPCHILDREN);
	}
	else
	{
		if (style & WS_CLIPCHILDREN)
			SetWindowLongPtr(hwnd, GWL_STYLE, style & ~WS_CLIPCHILDREN);
	}
}

static void sync_controller_bounds(void)
{
	RECT client_rc;
	RECT target = s_pending_rect;

	if (!s_ctrl)
		return;
	if (s_game_hwnd && GetClientRect(s_game_hwnd, &client_rc) && s_sdl_window)
	{
		int sw = 0, sh = 0;
		int cw = client_rc.right - client_rc.left;
		int ch = client_rc.bottom - client_rc.top;
		SDL_GetWindowSize(s_sdl_window, &sw, &sh);
		if (sw > 0 && sh > 0 && cw > 0 && ch > 0 && (sw != cw || sh != ch))
		{
			target.left = (target.left * cw) / sw;
			target.right = (target.right * cw) / sw;
			target.top = (target.top * ch) / sh;
			target.bottom = (target.bottom * ch) / sh;
		}
	}
	ICoreWebView2Controller_put_Bounds(s_ctrl, target);
}

static HRESULT STDMETHODCALLTYPE wv_accel_invoke(
	ICoreWebView2AcceleratorKeyPressedEventHandler *This,
	ICoreWebView2Controller *sender,
	ICoreWebView2AcceleratorKeyPressedEventArgs *args)
{
	UINT vk = 0;
	COREWEBVIEW2_KEY_EVENT_KIND kind = COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN;
	(void)This;
	(void)sender;

	if (args &&
		SUCCEEDED(ICoreWebView2AcceleratorKeyPressedEventArgs_get_VirtualKey(args, &vk)) &&
		SUCCEEDED(ICoreWebView2AcceleratorKeyPressedEventArgs_get_KeyEventKind(args, &kind)))
	{
		if ((kind == COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN ||
			 kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN) &&
			(vk == VK_ESCAPE || vk == VK_F9))
		{
			ICoreWebView2AcceleratorKeyPressedEventArgs_put_Handled(args, TRUE);
			s_close_requested = 1;
			if (s_game_hwnd)
				SetFocus(s_game_hwnd);
		}
	}
	return S_OK;
}

static HRESULT STDMETHODCALLTYPE wv_msg_invoke(
	ICoreWebView2WebMessageReceivedEventHandler *This,
	ICoreWebView2 *sender,
	ICoreWebView2WebMessageReceivedEventArgs *args)
{
	LPWSTR wmsg = NULL;
	(void)This;
	(void)sender;

	if (args && SUCCEEDED(ICoreWebView2WebMessageReceivedEventArgs_TryGetWebMessageAsString(args, &wmsg)) && wmsg)
	{
		char msg[1024];
		WideCharToMultiByte(CP_UTF8, 0, wmsg, -1, msg, sizeof(msg), NULL, NULL);
		CoTaskMemFree(wmsg);
		if (!strcmp(msg, "close"))
		{
			s_close_requested = 1;
			if (s_game_hwnd)
				SetFocus(s_game_hwnd);
		}
		else if (!strncmp(msg, "copy:", 5))
		{
			SDL_SetClipboardText(msg + 5);
		}
		else if (!strncmp(msg, "open_external:", 14))
		{
			SDL_OpenURL(msg + 14);
		}
	}
	return S_OK;
}

static HRESULT STDMETHODCALLTYPE wv_nav_start_invoke(
	ICoreWebView2NavigationStartingEventHandler *This,
	ICoreWebView2 *sender,
	ICoreWebView2NavigationStartingEventArgs *args)
{
	LPWSTR wuri = NULL;
	(void)This;
	(void)sender;

	s_loading = 1;
	if (args && SUCCEEDED(ICoreWebView2NavigationStartingEventArgs_get_Uri(args, &wuri)) && wuri)
	{
		WideCharToMultiByte(CP_UTF8, 0, wuri, -1, s_current_url, sizeof(s_current_url), NULL, NULL);
		CoTaskMemFree(wuri);
	}
	return S_OK;
}

static HRESULT STDMETHODCALLTYPE wv_nav_done_invoke(
	ICoreWebView2NavigationCompletedEventHandler *This,
	ICoreWebView2 *sender,
	ICoreWebView2NavigationCompletedEventArgs *args)
{
	LPWSTR wuri = NULL;
	wchar_t script[6144];
	(void)This;
	(void)args;

	s_loading = 0;
	if (sender && SUCCEEDED(ICoreWebView2_get_Source(sender, &wuri)) && wuri)
	{
		WideCharToMultiByte(CP_UTF8, 0, wuri, -1, s_current_url, sizeof(s_current_url), NULL, NULL);
		CoTaskMemFree(wuri);
	}
	if (sender)
	{
		build_guide_script(script, 6144);
		ICoreWebView2_ExecuteScript(sender, script, NULL);
	}
	return S_OK;
}

static const ICoreWebView2AcceleratorKeyPressedEventHandlerVtbl k_accel_vtbl = {
	wv_accel_qi,
	(ULONG(STDMETHODCALLTYPE *)(ICoreWebView2AcceleratorKeyPressedEventHandler *))wv_unk_addref,
	(ULONG(STDMETHODCALLTYPE *)(ICoreWebView2AcceleratorKeyPressedEventHandler *))wv_unk_release,
	wv_accel_invoke
};
static wv_accel_handler s_accel_handler = { &k_accel_vtbl, 1 };

static const ICoreWebView2WebMessageReceivedEventHandlerVtbl k_msg_vtbl = {
	wv_msg_qi,
	(ULONG(STDMETHODCALLTYPE *)(ICoreWebView2WebMessageReceivedEventHandler *))wv_unk_addref,
	(ULONG(STDMETHODCALLTYPE *)(ICoreWebView2WebMessageReceivedEventHandler *))wv_unk_release,
	wv_msg_invoke
};
static wv_msg_handler s_msg_handler = { &k_msg_vtbl, 1 };

static const ICoreWebView2NavigationStartingEventHandlerVtbl k_nav_start_vtbl = {
	wv_nav_start_qi,
	(ULONG(STDMETHODCALLTYPE *)(ICoreWebView2NavigationStartingEventHandler *))wv_unk_addref,
	(ULONG(STDMETHODCALLTYPE *)(ICoreWebView2NavigationStartingEventHandler *))wv_unk_release,
	wv_nav_start_invoke
};
static wv_nav_start_handler s_nav_start_handler = { &k_nav_start_vtbl, 1 };

static const ICoreWebView2NavigationCompletedEventHandlerVtbl k_nav_done_vtbl = {
	wv_nav_done_qi,
	(ULONG(STDMETHODCALLTYPE *)(ICoreWebView2NavigationCompletedEventHandler *))wv_unk_addref,
	(ULONG(STDMETHODCALLTYPE *)(ICoreWebView2NavigationCompletedEventHandler *))wv_unk_release,
	wv_nav_done_invoke
};
static wv_nav_done_handler s_nav_done_handler = { &k_nav_done_vtbl, 1 };

static HRESULT STDMETHODCALLTYPE wv_ctrl_created(
	ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *This,
	HRESULT errorCode,
	ICoreWebView2Controller *ctrl)
{
	ICoreWebView2Controller2 *ctrl2 = NULL;
	ICoreWebView2Settings *settings = NULL;
	EventRegistrationToken tok = { 0 };
	wchar_t script[6144];
	wchar_t wurl[1024];
	(void)This;

	s_ctrl_creating = 0;
	if (FAILED(errorCode) || !ctrl)
	{
		s_init_failed = 1;
		return S_OK;
	}

	s_ctrl = ctrl;
	ICoreWebView2Controller_AddRef(s_ctrl);
	if (FAILED(ICoreWebView2Controller_get_CoreWebView2(s_ctrl, &s_webview)) || !s_webview)
	{
		s_init_failed = 1;
		return S_OK;
	}

	if (SUCCEEDED(ICoreWebView2Controller_QueryInterface(s_ctrl, &IID_ICoreWebView2Controller2, (void **)&ctrl2)) && ctrl2)
	{
		COREWEBVIEW2_COLOR bg = { 255, 7, 18, 34 };
		ICoreWebView2Controller2_put_DefaultBackgroundColor(ctrl2, bg);
		ICoreWebView2Controller2_Release(ctrl2);
	}

	if (SUCCEEDED(ICoreWebView2_get_Settings(s_webview, &settings)) && settings)
	{
		ICoreWebView2Settings_put_AreDefaultContextMenusEnabled(settings, FALSE);
		ICoreWebView2Settings_put_IsStatusBarEnabled(settings, FALSE);
		ICoreWebView2Settings_put_AreDevToolsEnabled(settings, FALSE);
		ICoreWebView2Settings_put_IsWebMessageEnabled(settings, TRUE);
		ICoreWebView2Settings_put_IsScriptEnabled(settings, TRUE);
		ICoreWebView2Settings_put_AreDefaultScriptDialogsEnabled(settings, TRUE);
		ICoreWebView2Settings_Release(settings);
	}

	ICoreWebView2Controller_add_AcceleratorKeyPressed(s_ctrl, (ICoreWebView2AcceleratorKeyPressedEventHandler *)&s_accel_handler, &tok);
	ICoreWebView2_add_WebMessageReceived(s_webview, (ICoreWebView2WebMessageReceivedEventHandler *)&s_msg_handler, &tok);
	ICoreWebView2_add_NavigationStarting(s_webview, (ICoreWebView2NavigationStartingEventHandler *)&s_nav_start_handler, &tok);
		ICoreWebView2_add_NavigationCompleted(s_webview, (ICoreWebView2NavigationCompletedEventHandler *)&s_nav_done_handler, &tok);

	build_guide_script(script, 6144);
	ICoreWebView2_AddScriptToExecuteOnDocumentCreated(s_webview, script, NULL);

	sync_controller_bounds();
	apply_clip_children(s_game_hwnd, s_open && s_visible);
	ICoreWebView2Controller_put_IsVisible(s_ctrl, (s_open && s_visible) ? TRUE : FALSE);
	if (s_open && s_visible)
		ICoreWebView2Controller_MoveFocus(s_ctrl, COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);

	if (s_pending_url[0])
	{
		to_wide(s_pending_url, wurl, 1024);
		s_loading = 1;
		ICoreWebView2_Navigate(s_webview, wurl);
	}
	return S_OK;
}

static const ICoreWebView2CreateCoreWebView2ControllerCompletedHandlerVtbl k_ctrl_vtbl = {
	wv_ctrl_qi,
	(ULONG(STDMETHODCALLTYPE *)(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *))wv_unk_addref,
	(ULONG(STDMETHODCALLTYPE *)(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *))wv_unk_release,
	wv_ctrl_created
};
static wv_ctrl_handler s_ctrl_handler = { &k_ctrl_vtbl, 1 };

static HRESULT STDMETHODCALLTYPE wv_env_created(
	ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *This,
	HRESULT errorCode,
	ICoreWebView2Environment *env)
{
	(void)This;
	s_env_creating = 0;
	if (FAILED(errorCode) || !env || !s_game_hwnd)
	{
		s_init_failed = 1;
		return S_OK;
	}
	s_env = env;
	ICoreWebView2Environment_AddRef(s_env);
	s_ctrl_creating = 1;
	ICoreWebView2Environment_CreateCoreWebView2Controller(
		s_env,
		s_game_hwnd,
		(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *)&s_ctrl_handler);
	return S_OK;
}

static const ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandlerVtbl k_env_vtbl = {
	wv_env_qi,
	(ULONG(STDMETHODCALLTYPE *)(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *))wv_unk_addref,
	(ULONG(STDMETHODCALLTYPE *)(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *))wv_unk_release,
	wv_env_created
};
static wv_env_handler s_env_handler = { &k_env_vtbl, 1 };

int win32_webview_available(void)
{
	return (!s_init_failed && ensure_loader()) ? 1 : 0;
}

int win32_webview_open(
	SDL_Window *window,
	const char *data_root,
	const char *url,
	int x, int y, int w, int h,
	unsigned long accent_argb,
	unsigned long panel_argb,
	unsigned long panel_bot_argb)
{
	HWND hwnd;
	int same_site;

	if (!url || !url[0] || s_init_failed || !ensure_loader())
		return 0;

	same_site = (!s_loading && is_halostats_url(s_current_url) && is_halostats_url(url)) ? 1 : 0;

	s_sdl_window = window;
	hwnd = window ? (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL) : NULL;
	if (!hwnd)
		return 0;
	s_game_hwnd = hwnd;

	s_pending_rect.left = x;
	s_pending_rect.top = y;
	s_pending_rect.right = x + w;
	s_pending_rect.bottom = y + h;
	s_accent_argb = accent_argb ? accent_argb : 0xFF2896FFUL;
	s_panel_argb = panel_argb ? panel_argb : 0xD80A2649UL;
	s_panel_bot_argb = panel_bot_argb ? panel_bot_argb : 0xEB050D1CUL;

	snprintf(s_pending_url, sizeof(s_pending_url), "%s", url);
	snprintf(s_current_url, sizeof(s_current_url), "%s", url);
	s_open = 1;
	s_visible = 1;
	s_close_requested = 0;

	if (s_webview && s_ctrl)
	{
		wchar_t script[6144];
		wchar_t wurl[1024];

		build_guide_script(script, 6144);
		ICoreWebView2_ExecuteScript(s_webview, script, NULL);
		if (same_site)
		{
			char esc[1280];
			char route_js[1600];
			wchar_t wroute[1600];

			js_escape_url(url, esc, sizeof(esc));
			snprintf(route_js, sizeof(route_js),
				"(function(){var u='%s';if(window.history&&history.replaceState)history.replaceState(null,'',u);"
				"if(typeof window.__faberRoute==='function')window.__faberRoute(u);else location.href=u;})();",
				esc);
			to_wide(route_js, wroute, 1600);
			ICoreWebView2_ExecuteScript(s_webview, wroute, NULL);
		}
		else
		{
			to_wide(url, wurl, 1024);
			s_loading = 1;
			ICoreWebView2_Navigate(s_webview, wurl);
		}
		sync_controller_bounds();
		apply_clip_children(s_game_hwnd, 1);
		ICoreWebView2Controller_put_IsVisible(s_ctrl, TRUE);
		ICoreWebView2Controller_MoveFocus(s_ctrl, COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
		return 1;
	}

	if (!s_env_creating && !s_ctrl_creating)
	{
		char data_dir[MAX_PATH];
		char cache_utf8[MAX_PATH];
		wchar_t cache_wide[MAX_PATH];

		if (data_root && data_root[0])
		{
			snprintf(data_dir, sizeof(data_dir), "%s\\Faber_data", data_root);
			snprintf(cache_utf8, sizeof(cache_utf8), "%s\\Faber_data\\webview_cache", data_root);
		}
		else
		{
			snprintf(data_dir, sizeof(data_dir), "Faber_data");
			snprintf(cache_utf8, sizeof(cache_utf8), "Faber_data\\webview_cache");
		}
		CreateDirectoryA(data_dir, NULL);
		CreateDirectoryA(cache_utf8, NULL);
		to_wide(cache_utf8, cache_wide, MAX_PATH);

		s_loading = 1;
		s_env_creating = 1;
		if (FAILED(s_fn_create_env(NULL, cache_wide, NULL,
			(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *)&s_env_handler)))
		{
			s_env_creating = 0;
			s_init_failed = 1;
			s_open = 0;
			s_visible = 0;
			return 0;
		}
	}
	return 1;
}

void win32_webview_set_bounds(int x, int y, int w, int h, int visible)
{
	s_pending_rect.left = x;
	s_pending_rect.top = y;
	s_pending_rect.right = x + w;
	s_pending_rect.bottom = y + h;
	s_visible = visible ? 1 : 0;

	if (s_ctrl)
	{
		int show = (s_open && s_visible) ? 1 : 0;
		sync_controller_bounds();
		apply_clip_children(s_game_hwnd, show);
		ICoreWebView2Controller_put_IsVisible(s_ctrl, show ? TRUE : FALSE);
	}
}

void win32_webview_navigate(const char *url)
{
	if (!url || !url[0])
		return;
	snprintf(s_pending_url, sizeof(s_pending_url), "%s", url);
	snprintf(s_current_url, sizeof(s_current_url), "%s", url);
	if (s_webview)
	{
		wchar_t wurl[1024];
		to_wide(url, wurl, 1024);
		s_loading = 1;
		ICoreWebView2_Navigate(s_webview, wurl);
	}
}

void win32_webview_go_back(void)
{
	if (s_webview)
		ICoreWebView2_GoBack(s_webview);
}

void win32_webview_reload(void)
{
	if (s_webview)
	{
		s_loading = 1;
		ICoreWebView2_Reload(s_webview);
	}
}

void win32_webview_close(void)
{
	s_open = 0;
	s_visible = 0;
	s_loading = 0;
	s_close_requested = 0;
	if (s_ctrl)
	{
		ICoreWebView2Controller_put_IsVisible(s_ctrl, FALSE);
		apply_clip_children(s_game_hwnd, 0);
	}
	if (s_game_hwnd)
		SetFocus(s_game_hwnd);
}

void win32_webview_update(void)
{
	if (!s_ctrl)
		return;
	if (s_open && s_visible)
		sync_controller_bounds();
}

int win32_webview_is_open(void)
{
	return s_open;
}

int win32_webview_is_loading(void)
{
	return s_loading;
}

int win32_webview_poll_close_requested(void)
{
	int r = s_close_requested;
	s_close_requested = 0;
	return r;
}

void win32_webview_get_url(char *out, unsigned long cap)
{
	if (!out || cap == 0)
		return;
	snprintf(out, (size_t)cap, "%s", s_current_url);
}
