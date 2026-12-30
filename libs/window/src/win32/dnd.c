/* OLE drag sources, data objects and drop targets (ADR-0086). */
#include "input/drag.h"
#include "win32/internal.h"
#include <limits.h>

static const portico_window_drag_actions drag_actions = {
    .copy = DROPEFFECT_COPY,
    .move = DROPEFFECT_MOVE,
    .link = DROPEFFECT_LINK,
};

/* --- Drop Target Implementation (Receiving drops) --- */

static HRESULT STDMETHODCALLTYPE dt_QueryInterface(IDropTarget *This, REFIID riid,
                                                   void **ppvObject) {
    if (!ppvObject)
        return E_POINTER;
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IDropTarget)) {
        *ppvObject = This;
        This->lpVtbl->AddRef(This);
        return S_OK;
    }
    *ppvObject = nullptr;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dt_AddRef(IDropTarget *This) {
    w32_drop_target_impl *impl = (w32_drop_target_impl *)This;
    return (ULONG)InterlockedIncrement(&impl->ref_count);
}

static ULONG STDMETHODCALLTYPE dt_Release(IDropTarget *This) {
    w32_drop_target_impl *impl = (w32_drop_target_impl *)This;
    LONG c = InterlockedDecrement(&impl->ref_count);
    return (ULONG)(c > 0 ? c : 0);
}

static HRESULT STDMETHODCALLTYPE dt_DragEnter(IDropTarget *This, IDataObject *pDataObj,
                                              DWORD grfKeyState, POINTL pt, DWORD *pdwEffect) {
    w32_drop_target_impl *impl = (w32_drop_target_impl *)This;
    impl->pl->drag_inside = true;
    (void)pDataObj;
    (void)grfKeyState;
    (void)pt;
    if (pdwEffect)
        *pdwEffect &= (impl->pl->ui && impl->pl->ui->drop) ? DROPEFFECT_COPY : DROPEFFECT_NONE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dt_DragOver(IDropTarget *This, DWORD grfKeyState, POINTL pt,
                                             DWORD *pdwEffect) {
    w32_drop_target_impl *impl = (w32_drop_target_impl *)This;
    (void)grfKeyState;
    (void)pt;
    if (pdwEffect)
        *pdwEffect &= (impl->pl->ui && impl->pl->ui->drop) ? DROPEFFECT_COPY : DROPEFFECT_NONE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dt_DragLeave(IDropTarget *This) {
    w32_drop_target_impl *impl = (w32_drop_target_impl *)This;
    impl->pl->drag_inside = false;
    return S_OK;
}

static bool deliver_text(w32_platform *pl, const wchar_t *text, portico_window_point pos) {
    int len = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1)
        return false;
    char *utf8 = malloc((size_t)len);
    if (!utf8)
        return false;
    const bool ok = WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, len, nullptr, nullptr) == len;
    if (ok) {
        portico_window__ui_drop(pl->ui, utf8, (size_t)(len - 1), pos);
    }
    free(utf8);
    return ok;
}

static HRESULT STDMETHODCALLTYPE dt_Drop(IDropTarget *This, IDataObject *pDataObj,
                                         DWORD grfKeyState, POINTL pt, DWORD *pdwEffect) {
    (void)grfKeyState;
    w32_drop_target_impl *impl = (w32_drop_target_impl *)This;
    impl->pl->drag_inside = false;
    if (!pdwEffect)
        return E_POINTER;
    const bool copy = (*pdwEffect & DROPEFFECT_COPY) != 0;
    *pdwEffect = DROPEFFECT_NONE;
    if (!copy || !impl->pl->ui || !impl->pl->ui->drop || !pDataObj)
        return S_OK;

    POINT p = {pt.x, pt.y};
    ScreenToClient(impl->pl->hwnd, &p);
    float scale = (impl->pl->scale > 0.0f) ? impl->pl->scale : 1.0f;
    portico_window_point drop_pos = {(float)p.x / scale, (float)p.y / scale};

    FORMATETC fmt_text = {CF_UNICODETEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM med = {};
    if (SUCCEEDED(pDataObj->lpVtbl->GetData(pDataObj, &fmt_text, &med))) {
        const wchar_t *wstr = (const wchar_t *)GlobalLock(med.hGlobal);
        if (wstr) {
            if (deliver_text(impl->pl, wstr, drop_pos))
                *pdwEffect = DROPEFFECT_COPY;
            GlobalUnlock(med.hGlobal);
        }
        ReleaseStgMedium(&med);
    } else {
        FORMATETC fmt_file = {CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        if (SUCCEEDED(pDataObj->lpVtbl->GetData(pDataObj, &fmt_file, &med))) {
            HDROP hdrop = (HDROP)med.hGlobal;
            const UINT len = DragQueryFileW(hdrop, 0, nullptr, 0);
            if (len && len < UINT_MAX && (size_t)len < SIZE_MAX / sizeof(wchar_t)) {
                wchar_t *path = malloc(((size_t)len + 1) * sizeof(*path));
                if (path && DragQueryFileW(hdrop, 0, path, len + 1) == len &&
                    deliver_text(impl->pl, path, drop_pos))
                    *pdwEffect = DROPEFFECT_COPY;
                free(path);
            }
            ReleaseStgMedium(&med);
        }
    }
    return S_OK;
}

static IDropTargetVtbl g_drop_target_vtbl = {
    .QueryInterface = dt_QueryInterface,
    .AddRef = dt_AddRef,
    .Release = dt_Release,
    .DragEnter = dt_DragEnter,
    .DragOver = dt_DragOver,
    .DragLeave = dt_DragLeave,
    .Drop = dt_Drop,
};

/* --- Drop Source Implementation (Initiating drag) --- */

typedef struct w32_drop_source_impl {
    IDropSource source;
    LONG ref_count;
    w32_platform *pl;
} w32_drop_source_impl;

static HRESULT STDMETHODCALLTYPE ds_QueryInterface(IDropSource *This, REFIID riid,
                                                   void **ppvObject) {
    if (!ppvObject)
        return E_POINTER;
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IDropSource)) {
        *ppvObject = This;
        This->lpVtbl->AddRef(This);
        return S_OK;
    }
    *ppvObject = nullptr;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE ds_AddRef(IDropSource *This) {
    w32_drop_source_impl *impl = (w32_drop_source_impl *)This;
    return (ULONG)InterlockedIncrement(&impl->ref_count);
}

static ULONG STDMETHODCALLTYPE ds_Release(IDropSource *This) {
    w32_drop_source_impl *impl = (w32_drop_source_impl *)This;
    LONG c = InterlockedDecrement(&impl->ref_count);
    return (ULONG)(c > 0 ? c : 0);
}

static HRESULT STDMETHODCALLTYPE ds_QueryContinueDrag(IDropSource *This, BOOL fEscapePressed,
                                                      DWORD grfKeyState) {
    w32_drop_source_impl *impl = (w32_drop_source_impl *)This;
    if (fEscapePressed || impl->pl->drag_cancelled)
        return DRAGDROP_S_CANCEL;
    if (!(grfKeyState & (MK_LBUTTON | MK_RBUTTON)))
        return DRAGDROP_S_DROP;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE ds_GiveFeedback(IDropSource *This, DWORD dwEffect) {
    (void)This;
    (void)dwEffect;
    return DRAGDROP_S_USEDEFAULTCURSORS;
}

static IDropSourceVtbl g_drop_source_vtbl = {
    .QueryInterface = ds_QueryInterface,
    .AddRef = ds_AddRef,
    .Release = ds_Release,
    .QueryContinueDrag = ds_QueryContinueDrag,
    .GiveFeedback = ds_GiveFeedback,
};

/* --- Data Object Implementation (Payload container) --- */

typedef struct w32_data_object_impl {
    IDataObject data_obj;
    LONG ref_count;
    wchar_t *text_w;
} w32_data_object_impl;

static HRESULT STDMETHODCALLTYPE do_QueryInterface(IDataObject *This, REFIID riid,
                                                   void **ppvObject) {
    if (!ppvObject)
        return E_POINTER;
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IDataObject)) {
        *ppvObject = This;
        This->lpVtbl->AddRef(This);
        return S_OK;
    }
    *ppvObject = nullptr;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE do_AddRef(IDataObject *This) {
    w32_data_object_impl *impl = (w32_data_object_impl *)This;
    return (ULONG)InterlockedIncrement(&impl->ref_count);
}

static ULONG STDMETHODCALLTYPE do_Release(IDataObject *This) {
    w32_data_object_impl *impl = (w32_data_object_impl *)This;
    LONG c = InterlockedDecrement(&impl->ref_count);
    return (ULONG)(c > 0 ? c : 0);
}

static HRESULT STDMETHODCALLTYPE do_GetData(IDataObject *This, FORMATETC *pformatetcIn,
                                            STGMEDIUM *pmedium) {
    w32_data_object_impl *impl = (w32_data_object_impl *)This;
    if (!pformatetcIn || !pmedium)
        return E_POINTER;
    if (pformatetcIn->cfFormat == CF_UNICODETEXT && (pformatetcIn->tymed & TYMED_HGLOBAL) &&
        impl->text_w) {
        size_t len = (wcslen(impl->text_w) + 1) * sizeof(wchar_t);
        HGLOBAL hg = GlobalAlloc(GHND, len);
        if (!hg)
            return E_OUTOFMEMORY;
        void *dst = GlobalLock(hg);
        if (!dst) {
            GlobalFree(hg);
            return E_OUTOFMEMORY;
        }
        memcpy(dst, impl->text_w, len);
        GlobalUnlock(hg);
        pmedium->tymed = TYMED_HGLOBAL;
        pmedium->hGlobal = hg;
        pmedium->pUnkForRelease = nullptr;
        return S_OK;
    }
    return DV_E_FORMATETC;
}

static HRESULT STDMETHODCALLTYPE do_GetDataHere(IDataObject *This, FORMATETC *pformatetc,
                                                STGMEDIUM *pmedium) {
    (void)This;
    (void)pformatetc;
    (void)pmedium;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE do_QueryGetData(IDataObject *This, FORMATETC *pformatetc) {
    w32_data_object_impl *impl = (w32_data_object_impl *)This;
    if (!pformatetc)
        return E_POINTER;
    if (pformatetc->cfFormat == CF_UNICODETEXT && (pformatetc->tymed & TYMED_HGLOBAL) &&
        impl->text_w)
        return S_OK;
    return DV_E_FORMATETC;
}

static HRESULT STDMETHODCALLTYPE do_GetCanonicalFormatEtc(IDataObject *This,
                                                          FORMATETC *pformatectIn,
                                                          FORMATETC *pformatetcOut) {
    (void)This;
    (void)pformatectIn;
    (void)pformatetcOut;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE do_SetData(IDataObject *This, FORMATETC *pformatetc,
                                            STGMEDIUM *pmedium, BOOL fRelease) {
    (void)This;
    (void)pformatetc;
    (void)pmedium;
    (void)fRelease;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE do_EnumFormatEtc(IDataObject *This, DWORD dwDirection,
                                                  IEnumFORMATETC **ppenumFormatEtc) {
    (void)This;
    (void)dwDirection;
    if (ppenumFormatEtc)
        *ppenumFormatEtc = nullptr;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE do_DAdvise(IDataObject *This, FORMATETC *pformatetc, DWORD advf,
                                            IAdviseSink *pAdvSink, DWORD *pdwConnection) {
    (void)This;
    (void)pformatetc;
    (void)advf;
    (void)pAdvSink;
    (void)pdwConnection;
    return OLE_E_ADVISENOTSUPPORTED;
}

static HRESULT STDMETHODCALLTYPE do_DUnadvise(IDataObject *This, DWORD dwConnection) {
    (void)This;
    (void)dwConnection;
    return OLE_E_ADVISENOTSUPPORTED;
}

static HRESULT STDMETHODCALLTYPE do_EnumDAdvise(IDataObject *This, IEnumSTATDATA **ppenumAdvise) {
    (void)This;
    if (ppenumAdvise)
        *ppenumAdvise = nullptr;
    return OLE_E_ADVISENOTSUPPORTED;
}

static IDataObjectVtbl g_data_object_vtbl = {
    .QueryInterface = do_QueryInterface,
    .AddRef = do_AddRef,
    .Release = do_Release,
    .GetData = do_GetData,
    .GetDataHere = do_GetDataHere,
    .QueryGetData = do_QueryGetData,
    .GetCanonicalFormatEtc = do_GetCanonicalFormatEtc,
    .SetData = do_SetData,
    .EnumFormatEtc = do_EnumFormatEtc,
    .DAdvise = do_DAdvise,
    .DUnadvise = do_DUnadvise,
    .EnumDAdvise = do_EnumDAdvise,
};

PORTICO_WINDOW_API int portico_window_dnd_start(const portico_window_dnd_source *source) {
    w32_platform *pl = w32_active_platform();
    if (!pl || !pl->hwnd || !pl->ole_initialized || pl->drag_active || !source ||
        source->static_text_len > INT_MAX || !portico_window_drag_has_text(source))
        return -1;
    const DWORD effects = portico_window_drag_offer(drag_actions, source->actions);
    if (!effects)
        return -1;
    const portico_window_drag drag = {.actions = source->actions, .callbacks = source->callbacks};
    int len = (int)source->static_text_len;
    int wlen =
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source->static_text, len, nullptr, 0);
    if (wlen <= 0 || (size_t)wlen >= SIZE_MAX / sizeof(wchar_t))
        return -1;
    wchar_t *wstr = malloc(((size_t)wlen + 1) * sizeof(*wstr));
    if (!wstr || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source->static_text, len, wstr,
                                     wlen) != wlen) {
        free(wstr);
        return -1;
    }
    wstr[wlen] = L'\0';

    w32_data_object_impl data_obj = {
        .data_obj = {.lpVtbl = &g_data_object_vtbl},
        .ref_count = 1,
        .text_w = wstr,
    };
    w32_drop_source_impl drop_src = {
        .source = {.lpVtbl = &g_drop_source_vtbl},
        .ref_count = 1,
        .pl = pl,
    };

    pl->drag_active = true;
    pl->drag_cancelled = false;
    DWORD effect = DROPEFFECT_NONE;
    HRESULT hr = DoDragDrop(&data_obj.data_obj, &drop_src.source, effects, &effect);
    pl->drag_active = false;
    free(wstr);
    if (hr != DRAGDROP_S_DROP && hr != DRAGDROP_S_CANCEL)
        return -1;
    portico_window_drag_complete(drag_actions, drag,
                                 hr == DRAGDROP_S_DROP ? effect : DROPEFFECT_NONE);
    return 0;
}

PORTICO_WINDOW_API bool portico_window_dnd_is_active(void) {
    w32_platform *pl = w32_active_platform();
    return pl && (pl->drag_active || pl->drag_inside);
}

PORTICO_WINDOW_API void portico_window_dnd_cancel(void) {
    w32_platform *pl = w32_active_platform();
    if (pl && pl->drag_active)
        pl->drag_cancelled = true;
}

w32_drop_target_impl w32_drop_target(w32_platform *pl) {
    return (w32_drop_target_impl){
        .target = {.lpVtbl = &g_drop_target_vtbl},
        .ref_count = 1,
        .pl = pl,
    };
}
