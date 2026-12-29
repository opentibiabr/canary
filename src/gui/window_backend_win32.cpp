/**
 * Canary - A free and open-source MMORPG server emulator
 * Copyright (©) 2019–present OpenTibiaBR <opentibiabr@outlook.com>
 * Repository: https://github.com/opentibiabr/canary
 * License: https://github.com/opentibiabr/canary/blob/main/LICENSE
 * Contributors: https://github.com/opentibiabr/canary/graphs/contributors
 * Website: https://docs.opentibiabr.com/
 */

#include "gui/window_backend.hpp"

#ifndef NOMINMAX
	#define NOMINMAX
#endif
#include <Windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <dxgi.h>
#include <shellapi.h>
#include <wrl/client.h>

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#ifndef USE_PRECOMPILED_HEADERS
	#include <algorithm>
	#include <array>
	#include <optional>
	#include <utility>

	#include <fmt/format.h>
#endif

using Microsoft::WRL::ComPtr;

// The Dear ImGui header leaves this declaration to the application.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

namespace gui {
	namespace {
		constexpr auto WindowClassName = L"CanaryServerWindow";
		constexpr float InitialWidth = 1180.0F;
		constexpr float InitialHeight = 720.0F;
		constexpr float MinimumWidth = 860.0F;
		constexpr float MinimumHeight = 420.0F;
		/** Dear ImGui measures in one frame what it places in the next. */
		constexpr int HiddenFrames = 3;
		constexpr auto IconResource = L"MAINICON";

		std::wstring toWide(const std::string &text) {
			const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
			std::wstring wide(static_cast<size_t>(std::max(length, 0)), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), length);
			return wide;
		}

		std::string describe(const char* step, HRESULT result) {
			return fmt::format("{} failed (0x{:08X})", step, static_cast<uint32_t>(result));
		}

		/** Services and tasks that run without a signed-in user can create windows, but in a session without a screen. */
		bool canShowWindows() {
			USEROBJECTFLAGS flags {};
			// If Windows does not tell, creating the window decides.
			return !GetUserObjectInformationW(GetProcessWindowStation(), UOI_FLAGS, &flags, sizeof(flags), nullptr) || (flags.dwFlags & WSF_VISIBLE) != 0;
		}

		/** Per-monitor DPI for this thread only, so that the process-wide setting stays as it is. */
		void enableThreadDpiAwareness() {
			using SetContextFunction = HANDLE(WINAPI*)(HANDLE);
			const auto perMonitorV2 = reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4));
			const auto user32 = GetModuleHandleW(L"user32.dll");
			// Runtime lookup: Windows older than 10 1607 does not have it.
			const auto setContext = user32 ? reinterpret_cast<SetContextFunction>(GetProcAddress(user32, "SetThreadDpiAwarenessContext")) : nullptr; // NOSONAR: The Win32 API requires converting FARPROC to the typed function pointer.
			if (setContext) {
				setContext(perMonitorV2);
			}
		}
	}

	struct WindowBackend::Impl {
		HWND window = nullptr;
		ATOM windowClass = 0;
		bool win32Ready = false;
		bool rendererReady = false;
		bool closeRequested = false;
		bool occluded = false;
		bool lost = false;
		/** Frames still to draw before the window can be seen. */
		int hiddenFrames = 0;
		UINT pendingWidth = 0;
		UINT pendingHeight = 0;
		float scale = 1.0F;

		ComPtr<ID3D11Device> device;
		ComPtr<ID3D11DeviceContext> context;
		ComPtr<IDXGISwapChain> swapChain;
		ComPtr<ID3D11RenderTargetView> renderTarget;

		~Impl() {
			destroyRenderer();
			if (win32Ready) {
				ImGui_ImplWin32_Shutdown();
			}
			if (window) {
				DestroyWindow(window);
			}
			if (windowClass) {
				UnregisterClassW(WindowClassName, GetModuleHandleW(nullptr));
			}
		}

		static LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
			if (message == WM_NCCREATE) {
				const auto* creation = reinterpret_cast<const CREATESTRUCTW*>(lParam);
				SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(creation->lpCreateParams));
				return DefWindowProcW(window, message, wParam, lParam);
			}

			auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(window, GWLP_USERDATA));
			if (!self) {
				return DefWindowProcW(window, message, wParam, lParam);
			}
			if (self->win32Ready && ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam)) {
				return TRUE;
			}
			return self->handleMessage(window, message, wParam, lParam);
		}

		LRESULT handleMessage(HWND target, UINT message, WPARAM wParam, LPARAM lParam) {
			switch (message) {
				case WM_CLOSE:
					// The server decides when the window ends, so the default (destroying it) must not run.
					closeRequested = true;
					if (IsIconic(target)) {
						// Closed from the taskbar: the confirmation needs a window that can be seen.
						ShowWindow(target, SW_RESTORE);
					}
					return 0;
				case WM_SIZE:
					if (wParam != SIZE_MINIMIZED) {
						pendingWidth = LOWORD(lParam);
						pendingHeight = HIWORD(lParam);
					}
					return 0;
				case WM_GETMINMAXINFO: {
					auto* limits = reinterpret_cast<MINMAXINFO*>(lParam);
					limits->ptMinTrackSize = { static_cast<LONG>(MinimumWidth * scale), static_cast<LONG>(MinimumHeight * scale) };
					return 0;
				}
				case WM_DPICHANGED: {
					const auto* suggested = reinterpret_cast<const RECT*>(lParam);
					scale = static_cast<float>(LOWORD(wParam)) / USER_DEFAULT_SCREEN_DPI;
					SetWindowPos(target, nullptr, suggested->left, suggested->top, suggested->right - suggested->left, suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
					return 0;
				}
				case WM_SYSCOMMAND:
					// Without a menu, Alt would only freeze the window in menu mode.
					if ((wParam & 0xFFF0) == SC_KEYMENU) {
						return 0;
					}
					break;
				default:
					break;
			}
			return DefWindowProcW(target, message, wParam, lParam);
		}

		std::string createWindow(const std::string &title, const std::optional<WindowPlacement> &placement) {
			const auto instance = GetModuleHandleW(nullptr);
			WNDCLASSEXW description {};
			description.cbSize = sizeof(description);
			description.lpfnWndProc = windowProcedure;
			description.hInstance = instance;
			description.hIcon = LoadIconW(instance, IconResource);
			// IDC_ARROW, whose macro is narrow because the project does not define UNICODE.
			description.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
			description.lpszClassName = WindowClassName;
			windowClass = RegisterClassExW(&description);
			if (!windowClass) {
				return describe("RegisterClassEx", HRESULT_FROM_WIN32(GetLastError()));
			}

			// The title bar has to be on a screen: without it the window could not be moved back.
			const RECT titleBar = placement ? RECT { placement->left, placement->top, placement->left + placement->width, placement->top + 1 } : RECT {};
			const auto placementMonitor = placement ? MonitorFromRect(&titleBar, MONITOR_DEFAULTTONULL) : nullptr;
			const auto monitor = placementMonitor ? placementMonitor : MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
			scale = ImGui_ImplWin32_GetDpiScaleForMonitor(monitor);
			MONITORINFO monitorInfo {};
			monitorInfo.cbSize = sizeof(monitorInfo);
			GetMonitorInfoW(monitor, &monitorInfo);
			const auto &area = monitorInfo.rcWork;
			int left = CW_USEDEFAULT;
			int top = CW_USEDEFAULT;
			int width = std::min(static_cast<int>(InitialWidth * scale), static_cast<int>(area.right - area.left));
			int height = std::min(static_cast<int>(InitialHeight * scale), static_cast<int>(area.bottom - area.top));
			if (placementMonitor) {
				// Created there, and not moved there later, so that the scale of that monitor does not resize it.
				left = placement->left;
				top = placement->top;
				width = placement->width;
				height = placement->height;
			}

			window = CreateWindowExW(0, WindowClassName, toWide(title).c_str(), WS_OVERLAPPEDWINDOW, left, top, width, height, nullptr, nullptr, instance, this);
			if (!window) {
				return describe("CreateWindowEx", HRESULT_FROM_WIN32(GetLastError()));
			}

			return {};
		}

		/** Unlike a hidden window, it has its final size and Windows treats it as open. */
		void setCloaked(BOOL isCloaked) const {
			(void)DwmSetWindowAttribute(window, DWMWA_CLOAK, &isCloaked, sizeof(isCloaked));
		}

		void show(bool isMaximized) {
			STARTUPINFOW startup {};
			startup.cb = sizeof(startup);
			GetStartupInfoW(&startup);
			const bool isMinimized = (startup.dwFlags & STARTF_USESHOWWINDOW) != 0 && (startup.wShowWindow == SW_SHOWMINIMIZED || startup.wShowWindow == SW_MINIMIZE || startup.wShowWindow == SW_SHOWMINNOACTIVE);
			if (!isMinimized) {
				// Without this the window would flash empty until the first frame.
				hiddenFrames = HiddenFrames;
				setCloaked(TRUE);
				ShowWindow(window, isMaximized ? SW_SHOWMAXIMIZED : SW_SHOWDEFAULT);
				return;
			}
			// Whoever started the server asked for a minimized window.
			ShowWindow(window, SW_SHOWDEFAULT);
			if (!isMaximized) {
				return;
			}
			WINDOWPLACEMENT native {};
			native.length = sizeof(native);
			if (GetWindowPlacement(window, &native)) {
				native.flags = WPF_RESTORETOMAXIMIZED;
				native.showCmd = SW_SHOWMINNOACTIVE;
				SetWindowPlacement(window, &native);
			}
		}

		HRESULT createDevice(D3D_DRIVER_TYPE driverType) {
			DXGI_SWAP_CHAIN_DESC description {};
			description.BufferCount = 2;
			description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
			description.OutputWindow = window;
			description.SampleDesc.Count = 1;
			description.Windowed = TRUE;
			description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

			constexpr std::array featureLevels { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
			return D3D11CreateDeviceAndSwapChain(
				nullptr, driverType, nullptr, 0, featureLevels.data(), static_cast<UINT>(featureLevels.size()), D3D11_SDK_VERSION,
				&description, swapChain.ReleaseAndGetAddressOf(), device.ReleaseAndGetAddressOf(), nullptr, context.ReleaseAndGetAddressOf()
			);
		}

		HRESULT createRenderTarget() {
			ComPtr<ID3D11Texture2D> backBuffer;
			if (const auto result = swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)); FAILED(result)) {
				return result;
			}
			return device->CreateRenderTargetView(backBuffer.Get(), nullptr, renderTarget.ReleaseAndGetAddressOf());
		}

		std::string createRenderer() {
			// Servers often run without a graphics driver: WARP renders in software and ships with Windows.
			auto result = createDevice(D3D_DRIVER_TYPE_HARDWARE);
			if (FAILED(result)) {
				result = createDevice(D3D_DRIVER_TYPE_WARP);
			}
			if (FAILED(result)) {
				return describe("D3D11CreateDeviceAndSwapChain", result);
			}

			// DXGI would otherwise take Alt+Enter over and go full screen.
			ComPtr<IDXGIFactory> factory;
			if (SUCCEEDED(swapChain->GetParent(IID_PPV_ARGS(&factory)))) {
				(void)factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
			}

			if (result = createRenderTarget(); FAILED(result)) {
				return describe("CreateRenderTargetView", result);
			}
			if (!ImGui_ImplDX11_Init(device.Get(), context.Get())) {
				return "ImGui_ImplDX11_Init failed";
			}
			rendererReady = true;
			return {};
		}

		void destroyRenderer() {
			if (std::exchange(rendererReady, false)) {
				ImGui_ImplDX11_Shutdown();
			}
			renderTarget.Reset();
			swapChain.Reset();
			context.Reset();
			device.Reset();
		}

		/** A driver update or a remote desktop session can take the device away; one new device is worth a try. */
		void recreateRenderer() {
			destroyRenderer();
			lost = !createRenderer().empty();
		}

		void applyPendingResize() {
			if (pendingWidth == 0 || pendingHeight == 0) {
				return;
			}
			const auto width = std::exchange(pendingWidth, 0);
			const auto height = std::exchange(pendingHeight, 0);
			renderTarget.Reset();
			if (FAILED(swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0)) || FAILED(createRenderTarget())) {
				recreateRenderer();
			}
		}
	};

	WindowBackend::WindowBackend() :
		impl(std::make_unique<Impl>()) { }

	WindowBackend::~WindowBackend() = default;

	Language WindowBackend::systemLanguage() {
		return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_PORTUGUESE ? Language::Portuguese : Language::English;
	}

	void WindowBackend::openFile(const std::filesystem::path &path) {
		ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}

	std::vector<uint8_t> WindowBackend::loadSymbol(int size) {
		const auto icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), IconResource, IMAGE_ICON, size, size, LR_DEFAULTCOLOR));
		if (!icon) {
			return {};
		}

		std::vector<uint8_t> pixels(static_cast<size_t>(size) * static_cast<size_t>(size) * 4);
		ICONINFO info {};
		bool isRead = false;
		if (GetIconInfo(icon, &info)) {
			BITMAPINFO description {};
			description.bmiHeader.biSize = sizeof(description.bmiHeader);
			description.bmiHeader.biWidth = size;
			// Negative: from the top.
			description.bmiHeader.biHeight = -size;
			description.bmiHeader.biPlanes = 1;
			description.bmiHeader.biBitCount = 32;
			const auto screen = GetDC(nullptr);
			isRead = GetDIBits(screen, info.hbmColor, 0, static_cast<UINT>(size), pixels.data(), &description, DIB_RGB_COLORS) == size;
			ReleaseDC(nullptr, screen);
			DeleteObject(info.hbmColor);
			DeleteObject(info.hbmMask);
		}
		DestroyIcon(icon);
		if (!isRead) {
			return {};
		}
		// Windows gives BGRA.
		for (size_t pixel = 0; pixel < pixels.size(); pixel += 4) {
			std::swap(pixels[pixel], pixels[pixel + 2]);
		}
		return pixels;
	}

	float WindowBackend::scale() const {
		return impl->scale;
	}

	void WindowBackend::setTitleBar(bool isDark, uint32_t background, uint32_t text) {
		// Newer than some of the supported SDKs, so without their names.
		constexpr DWORD useDarkTitleBar = 20;
		constexpr DWORD captionColor = 35;
		constexpr DWORD textColor = 36;
		const BOOL dark = isDark;
		(void)DwmSetWindowAttribute(impl->window, useDarkTitleBar, &dark, sizeof(dark));
		(void)DwmSetWindowAttribute(impl->window, captionColor, &background, sizeof(background));
		(void)DwmSetWindowAttribute(impl->window, textColor, &text, sizeof(text));
	}

	std::string WindowBackend::open(const std::string &title, const std::optional<WindowPlacement> &placement) {
		if (!canShowWindows()) {
			return "this session has no screen";
		}

		SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
		enableThreadDpiAwareness();

		if (auto failure = impl->createWindow(title, placement); !failure.empty()) {
			return failure;
		}

		impl->win32Ready = ImGui_ImplWin32_Init(impl->window);
		if (!impl->win32Ready) {
			return "ImGui_ImplWin32_Init failed";
		}
		if (auto failure = impl->createRenderer(); !failure.empty()) {
			return failure;
		}

		impl->show(placement && placement->isMaximized);
		UpdateWindow(impl->window);
		return {};
	}

	WindowPlacement WindowBackend::placement() const {
		WINDOWPLACEMENT native {};
		native.length = sizeof(native);
		GetWindowPlacement(impl->window, &native);
		const bool isMinimized = IsIconic(impl->window) != FALSE;
		const bool isMaximized = isMinimized ? (native.flags & WPF_RESTORETOMAXIMIZED) != 0 : IsZoomed(impl->window) != FALSE;

		RECT area = native.rcNormalPosition;
		if (isMinimized || isMaximized) {
			// Windows gives this one relative to the area without the taskbar.
			MONITORINFO monitor {};
			monitor.cbSize = sizeof(monitor);
			if (GetMonitorInfoW(MonitorFromRect(&area, MONITOR_DEFAULTTONEAREST), &monitor)) {
				OffsetRect(&area, monitor.rcWork.left - monitor.rcMonitor.left, monitor.rcWork.top - monitor.rcMonitor.top);
			}
		} else {
			// Also right for a window snapped to a side of the screen.
			GetWindowRect(impl->window, &area);
		}
		return { area.left, area.top, area.right - area.left, area.bottom - area.top, isMaximized };
	}

	bool WindowBackend::processEvents(std::chrono::milliseconds timeout) {
		MsgWaitForMultipleObjectsEx(0, nullptr, static_cast<DWORD>(timeout.count()), QS_ALLINPUT, MWMO_INPUTAVAILABLE);

		bool handled = false;
		MSG message;
		while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
			TranslateMessage(&message);
			DispatchMessageW(&message);
			handled = true;
		}
		return handled;
	}

	bool WindowBackend::consumeCloseRequest() {
		return std::exchange(impl->closeRequested, false);
	}

	bool WindowBackend::isLost() const {
		return impl->lost;
	}

	bool WindowBackend::beginFrame() {
		if (impl->lost || IsIconic(impl->window)) {
			return false;
		}
		if (impl->occluded && impl->swapChain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED) {
			return false;
		}
		impl->occluded = false;

		impl->applyPendingResize();
		if (impl->lost) {
			return false;
		}

		ImGui_ImplDX11_NewFrame();
		ImGui_ImplWin32_NewFrame();
		ImGui::NewFrame();
		return true;
	}

	void WindowBackend::endFrame() {
		ImGui::Render();

		constexpr std::array<float, 4> background { 0.0F, 0.0F, 0.0F, 1.0F };
		impl->context->OMSetRenderTargets(1, impl->renderTarget.GetAddressOf(), nullptr);
		impl->context->ClearRenderTargetView(impl->renderTarget.Get(), background.data());
		ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

		const auto result = impl->swapChain->Present(1, 0);
		// A cloaked window counts as covered, but its frames have to be drawn.
		impl->occluded = result == DXGI_STATUS_OCCLUDED && impl->hiddenFrames == 0;
		if (impl->hiddenFrames > 0 && --impl->hiddenFrames == 0) {
			impl->setCloaked(FALSE);
		}
		if (result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET) {
			impl->recreateRenderer();
		}
	}
}
