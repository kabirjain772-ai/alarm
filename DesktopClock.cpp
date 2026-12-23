#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace
{
constexpr wchar_t WindowClassName[] = L"DigitalAlarmClockWindow";
constexpr UINT ClockTimerId = 1;
constexpr UINT ClockTimerIntervalMs = 250;
constexpr COLORREF BackgroundColor = RGB(15, 23, 42);
constexpr COLORREF PanelColor = RGB(30, 41, 59);
constexpr COLORREF PrimaryTextColor = RGB(241, 245, 249);
constexpr COLORREF MutedTextColor = RGB(148, 163, 184);
constexpr COLORREF AccentColor = RGB(56, 189, 248);
constexpr COLORREF GreenColor = RGB(52, 211, 153);
constexpr COLORREF RedColor = RGB(248, 113, 113);
constexpr COLORREF DividerColor = RGB(51, 65, 85);

enum ControlId
{
	HourEditId = 101,
	MinuteEditId,
	PeriodComboId,
	SetAlarmButtonId,
	StopAlarmButtonId,
	TestSoundButtonId,
	AlarmTextId,
	CountdownTextId,
	StatusTextId
};

struct AppState
{
	HWND window = nullptr;
	HWND clockText = nullptr;
	HWND hourEdit = nullptr;
	HWND minuteEdit = nullptr;
	HWND periodCombo = nullptr;
	HWND alarmText = nullptr;
	HWND countdownText = nullptr;
	HWND statusText = nullptr;
	HWND setButton = nullptr;
	HWND testButton = nullptr;
	HWND stopButton = nullptr;
	HFONT clockFont = nullptr;
	HFONT titleFont = nullptr;
	HFONT bodyFont = nullptr;
	HFONT inputFont = nullptr;
	bool alarmSet = false;
	bool alarmPlaying = false;
	bool testSoundPlaying = false;
	std::chrono::steady_clock::time_point testSoundEndsAt{};
	std::time_t alarmAt = 0;
	std::vector<char> soundWave;
	std::wstring lastClockText;
	std::wstring lastCountdownText;
};

AppState app;

std::wstring formatClock(const std::tm& time)
{
	const int hour = time.tm_hour % 12 == 0 ? 12 : time.tm_hour % 12;
	std::wostringstream output;
	output << std::setfill(L'0') << std::setw(2) << hour << L':'
		<< std::setw(2) << time.tm_min << L':' << std::setw(2) << time.tm_sec
		<< (time.tm_hour < 12 ? L" AM" : L" PM");
	return output.str();
}

std::wstring formatCountdown(std::time_t seconds)
{
	const auto total = static_cast<long long>(seconds);
	const auto hours = total / 3600;
	const auto minutes = (total % 3600) / 60;
	const auto remainder = total % 60;
	std::wostringstream output;
	output << std::setfill(L'0') << std::setw(2) << hours << L':'
		<< std::setw(2) << minutes << L':' << std::setw(2) << remainder;
	return output.str();
}

void setControlFont(HWND control, HFONT font)
{
	SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}

void setTextIfChanged(HWND control, std::wstring& previousText, const std::wstring& text)
{
	if (previousText != text)
	{
		SetWindowTextW(control, text.c_str());
		previousText = text;
	}
}

HWND createLabel(HWND parent, const wchar_t* text, HFONT font, int controlId = 0)
{
	HWND control = CreateWindowExW(0, L"STATIC", text,
		WS_CHILD | WS_VISIBLE | SS_CENTER,
		0, 0, 0, 0, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(controlId)),
		GetModuleHandleW(nullptr), nullptr);
	if (control) setControlFont(control, font);
	return control;
}

void layoutControls(HWND window)
{
	RECT client{};
	GetClientRect(window, &client);
	const int width = client.right;
	const int center = width / 2;
	const int centeredTop = (client.bottom - 470) / 2;
	const int top = centeredTop > 24 ? centeredTop : 24;

	SetWindowPos(GetDlgItem(window, AlarmTextId), nullptr, 32, top, width - 64, 28, SWP_NOZORDER);
	SetWindowPos(app.clockText, nullptr, 24, top + 42, width - 48, 84, SWP_NOZORDER);
	SetWindowPos(app.countdownText, nullptr, 24, top + 132, width - 48, 30, SWP_NOZORDER);
	SetWindowPos(app.alarmText, nullptr, 30, top + 174, width - 60, 28, SWP_NOZORDER);

	const int fieldY = top + 238;
	SetWindowPos(GetDlgItem(window, 110), nullptr, center - 195, fieldY + 9, 112, 26, SWP_NOZORDER);
	SetWindowPos(app.hourEdit, nullptr, center - 72, fieldY, 64, 42, SWP_NOZORDER);
	SetWindowPos(GetDlgItem(window, 111), nullptr, center - 4, fieldY + 1, 24, 40, SWP_NOZORDER);
	SetWindowPos(app.minuteEdit, nullptr, center + 22, fieldY, 64, 42, SWP_NOZORDER);
	SetWindowPos(app.periodCombo, nullptr, center + 98, fieldY, 90, 180, SWP_NOZORDER);

	const int buttonY = fieldY + 62;
	SetWindowPos(app.setButton, nullptr, center - 218, buttonY, 132, 44, SWP_NOZORDER);
	SetWindowPos(app.testButton, nullptr, center - 66, buttonY, 132, 44, SWP_NOZORDER);
	SetWindowPos(app.stopButton, nullptr, center + 86, buttonY, 132, 44, SWP_NOZORDER);
	SetWindowPos(app.statusText, nullptr, 30, buttonY + 58, width - 60, 36, SWP_NOZORDER);
}

void append16(std::vector<char>& data, std::uint16_t value)
{
	data.push_back(static_cast<char>(value & 0xff));
	data.push_back(static_cast<char>((value >> 8) & 0xff));
}

void append32(std::vector<char>& data, std::uint32_t value)
{
	append16(data, static_cast<std::uint16_t>(value & 0xffff));
	append16(data, static_cast<std::uint16_t>(value >> 16));
}

std::vector<char> makeAlarmWave()
{
	constexpr std::uint32_t sampleRate = 22050;
	constexpr std::uint32_t sampleCount = sampleRate * 7 / 10;
	constexpr std::uint32_t dataSize = sampleCount * sizeof(std::int16_t);
	std::vector<char> wave;
	wave.reserve(44 + dataSize);
	wave.insert(wave.end(), { 'R', 'I', 'F', 'F' });
	append32(wave, 36 + dataSize);
	wave.insert(wave.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' });
	append32(wave, 16);
	append16(wave, 1);
	append16(wave, 1);
	append32(wave, sampleRate);
	append32(wave, sampleRate * sizeof(std::int16_t));
	append16(wave, sizeof(std::int16_t));
	append16(wave, 16);
	wave.insert(wave.end(), { 'd', 'a', 't', 'a' });
	append32(wave, dataSize);

	for (std::uint32_t sample = 0; sample < sampleCount; ++sample)
	{
		const double time = static_cast<double>(sample) / sampleRate;
		double frequency = 0.0;
		if (time < 0.15) frequency = 880.0;
		else if (time >= 0.22 && time < 0.37) frequency = 660.0;
		const auto value = static_cast<std::int16_t>(frequency == 0.0 ? 0 :
			14000.0 * std::sin(6.283185307179586 * frequency * time));
		append16(wave, static_cast<std::uint16_t>(value));
	}
	return wave;
}

void stopAlarmSound()
{
	PlaySoundW(nullptr, nullptr, 0);
	app.soundWave.clear();
}

bool startAlarmSound(bool repeat)
{
	stopAlarmSound();
	app.soundWave = makeAlarmWave();
	DWORD flags = SND_ASYNC | SND_MEMORY | SND_NODEFAULT;
	if (repeat) flags |= SND_LOOP;
	if (!PlaySoundW(reinterpret_cast<LPCWSTR>(app.soundWave.data()), nullptr, flags))
	{
		PlaySoundW(nullptr, nullptr, 0);
		app.soundWave.clear();
		return false;
	}
	return true;
}

void testAlarmSound()
{
	if (app.alarmPlaying)
	{
		SetWindowTextW(app.statusText, L"Stop the active alarm before testing audio.");
		return;
	}
	if (!startAlarmSound(false))
	{
		SetWindowTextW(app.statusText, L"Windows could not play the test sound. Check output device and volume.");
		return;
	}
	app.testSoundPlaying = true;
	app.testSoundEndsAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(850);
	EnableWindow(app.stopButton, TRUE);
	SetWindowTextW(app.statusText, L"Playing a short alarm sound preview.");
}

void updateClock()
{
	const std::time_t now = std::time(nullptr);
	std::tm localTime{};
	if (localtime_s(&localTime, &now) != 0)
	{
		SetWindowTextW(app.statusText, L"Unable to read the system clock.");
		return;
	}

	setTextIfChanged(app.clockText, app.lastClockText, formatClock(localTime));
	if (app.alarmSet && !app.alarmPlaying)
	{
		if (now >= app.alarmAt)
		{
			app.testSoundPlaying = false;
			if (!startAlarmSound(true))
			{
				app.alarmSet = false;
				SetWindowTextW(app.statusText, L"Could not start alarm audio. Use Test Sound to check Windows audio output.");
				SetWindowTextW(app.alarmText, L"No alarm set");
				EnableWindow(app.stopButton, FALSE);
				return;
			}
			app.alarmPlaying = true;
			EnableWindow(app.stopButton, TRUE);
			EnableWindow(app.setButton, FALSE);
			SetWindowTextW(app.statusText, L"Alarm is ringing — Stop Alarm to silence it.");
		}
		else
		{
			setTextIfChanged(app.countdownText, app.lastCountdownText,
				L"RINGS IN  " + formatCountdown(app.alarmAt - now));
		}
	}
	else if (!app.alarmSet)
	{
		setTextIfChanged(app.countdownText, app.lastCountdownText,
			L"SET AN ALARM TO START THE COUNTDOWN");
	}

	if (app.testSoundPlaying && std::chrono::steady_clock::now() >= app.testSoundEndsAt)
	{
		app.testSoundPlaying = false;
		app.soundWave.clear();
		if (!app.alarmPlaying) EnableWindow(app.stopButton, FALSE);
		SetWindowTextW(app.statusText, L"Sound test finished.");
	}
}

void setAlarmFromFields()
{
	wchar_t hourText[8]{};
	wchar_t minuteText[8]{};
	GetWindowTextW(app.hourEdit, hourText, static_cast<int>(std::size(hourText)));
	GetWindowTextW(app.minuteEdit, minuteText, static_cast<int>(std::size(minuteText)));

	wchar_t* hourEnd = nullptr;
	wchar_t* minuteEnd = nullptr;
	const long hour = wcstol(hourText, &hourEnd, 10);
	const long minute = wcstol(minuteText, &minuteEnd, 10);
	const bool validHour = hourEnd != hourText && *hourEnd == L'\0' && hour >= 1 && hour <= 12;
	const bool validMinute = minuteEnd != minuteText && *minuteEnd == L'\0' && minute >= 0 && minute <= 59;
	if (!validHour || !validMinute)
	{
		SetWindowTextW(app.statusText, L"Enter an hour from 1–12 and minutes from 00–59.");
		return;
	}

	const int periodIndex = static_cast<int>(SendMessageW(app.periodCombo, CB_GETCURSEL, 0, 0));
	if (periodIndex == CB_ERR)
	{
		SetWindowTextW(app.statusText, L"Choose AM or PM.");
		return;
	}

	const std::time_t now = std::time(nullptr);
	std::tm alarmTime{};
	if (localtime_s(&alarmTime, &now) != 0)
	{
		SetWindowTextW(app.statusText, L"Unable to read the system clock.");
		return;
	}
	alarmTime.tm_hour = static_cast<int>(hour % 12) + (periodIndex == 1 ? 12 : 0);
	alarmTime.tm_min = static_cast<int>(minute);
	alarmTime.tm_sec = 0;
	alarmTime.tm_isdst = -1;
	app.alarmAt = std::mktime(&alarmTime);
	if (app.alarmAt == -1)
	{
		SetWindowTextW(app.statusText, L"Unable to schedule the alarm.");
		return;
	}
	if (app.alarmAt <= now)
	{
		++alarmTime.tm_mday;
		app.alarmAt = std::mktime(&alarmTime);
		if (app.alarmAt == -1)
		{
			SetWindowTextW(app.statusText, L"Unable to schedule the alarm for tomorrow.");
			return;
		}
	}

	std::wostringstream label;
	label << L"Alarm set for " << std::setfill(L'0') << std::setw(2) << hour << L':'
		<< std::setw(2) << minute << (periodIndex == 1 ? L" PM" : L" AM");
	app.alarmSet = true;
	SetWindowTextW(app.alarmText, label.str().c_str());
	SetWindowTextW(app.statusText, L"Alarm is set. Keep this window open for it to ring.");
	updateClock();
}

void stopAlarm()
{
	if (app.alarmPlaying)
	{
		stopAlarmSound();
		app.alarmPlaying = false;
		app.alarmSet = false;
		EnableWindow(app.stopButton, FALSE);
		EnableWindow(app.setButton, TRUE);
		SetWindowTextW(app.alarmText, L"No alarm set");
		SetWindowTextW(app.statusText, L"Alarm stopped.");
		setTextIfChanged(app.countdownText, app.lastCountdownText,
			L"SET AN ALARM TO START THE COUNTDOWN");
	}
	else if (app.testSoundPlaying)
	{
		stopAlarmSound();
		app.testSoundPlaying = false;
		EnableWindow(app.stopButton, FALSE);
		SetWindowTextW(app.statusText, app.alarmSet
			? L"Sound preview stopped. Alarm remains set."
			: L"Sound preview stopped.");
	}
}

LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
	case WM_CREATE:
	{
		app.window = window;
		app.clockFont = CreateFontW(48, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		app.titleFont = CreateFontW(16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		app.bodyFont = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		app.inputFont = CreateFontW(22, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

		createLabel(window, L"DIGITAL ALARM CLOCK", app.titleFont, AlarmTextId);
		app.clockText = createLabel(window, L"12:00:00 AM", app.clockFont);
		app.countdownText = createLabel(window, L"SET AN ALARM TO START THE COUNTDOWN", app.bodyFont);
		createLabel(window, L"ALARM TIME", app.titleFont, 110);
		app.hourEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
			WS_CHILD | WS_VISIBLE | ES_CENTER | ES_NUMBER | WS_TABSTOP,
			0, 0, 0, 0, window, reinterpret_cast<HMENU>(HourEditId), GetModuleHandleW(nullptr), nullptr);
		createLabel(window, L":", app.inputFont, 111);
		app.minuteEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
			WS_CHILD | WS_VISIBLE | ES_CENTER | ES_NUMBER | WS_TABSTOP,
			0, 0, 0, 0, window, reinterpret_cast<HMENU>(MinuteEditId), GetModuleHandleW(nullptr), nullptr);
		app.periodCombo = CreateWindowExW(0, L"COMBOBOX", nullptr,
			WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
			0, 0, 0, 0, window, reinterpret_cast<HMENU>(PeriodComboId), GetModuleHandleW(nullptr), nullptr);
		SendMessageW(app.periodCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"AM"));
		SendMessageW(app.periodCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"PM"));
		SendMessageW(app.periodCombo, CB_SETCURSEL, 0, 0);

		app.setButton = CreateWindowExW(0, L"BUTTON", L"Set Alarm",
			WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
			0, 0, 0, 0, window, reinterpret_cast<HMENU>(SetAlarmButtonId), GetModuleHandleW(nullptr), nullptr);
		app.testButton = CreateWindowExW(0, L"BUTTON", L"Test Sound",
			WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
			0, 0, 0, 0, window, reinterpret_cast<HMENU>(TestSoundButtonId), GetModuleHandleW(nullptr), nullptr);
		app.stopButton = CreateWindowExW(0, L"BUTTON", L"Stop Alarm",
			WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
			0, 0, 0, 0, window, reinterpret_cast<HMENU>(StopAlarmButtonId), GetModuleHandleW(nullptr), nullptr);
		app.alarmText = createLabel(window, L"No alarm set", app.bodyFont);
		app.statusText = createLabel(window, L"Choose an alarm time and select Set Alarm.", app.bodyFont, StatusTextId);

		setControlFont(app.hourEdit, app.inputFont);
		setControlFont(app.minuteEdit, app.inputFont);
		setControlFont(app.periodCombo, app.bodyFont);
		setControlFont(app.setButton, app.titleFont);
		setControlFont(app.testButton, app.titleFont);
		setControlFont(app.stopButton, app.titleFont);
		EnableWindow(app.stopButton, FALSE);
		layoutControls(window);
		SetTimer(window, ClockTimerId, ClockTimerIntervalMs, nullptr);
		updateClock();
		return 0;
	}
	case WM_SIZE:
		layoutControls(window);
		return 0;
	case WM_COMMAND:
		if (LOWORD(wParam) == SetAlarmButtonId && HIWORD(wParam) == BN_CLICKED)
		{
			setAlarmFromFields();
			return 0;
		}
		if (LOWORD(wParam) == TestSoundButtonId && HIWORD(wParam) == BN_CLICKED)
		{
			testAlarmSound();
			return 0;
		}
		if (LOWORD(wParam) == StopAlarmButtonId && HIWORD(wParam) == BN_CLICKED)
		{
			stopAlarm();
			return 0;
		}
		break;
	case WM_TIMER:
		if (wParam == ClockTimerId)
		{
			updateClock();
			return 0;
		}
		break;
	case WM_CTLCOLORSTATIC:
	{
		HDC dc = reinterpret_cast<HDC>(wParam);
		SetBkMode(dc, OPAQUE);
		SetBkColor(dc, PanelColor);
		HWND control = reinterpret_cast<HWND>(lParam);
		if (control == app.clockText) SetTextColor(dc, AccentColor);
		else if (control == app.countdownText) SetTextColor(dc, GreenColor);
		else if (control == app.statusText) SetTextColor(dc, MutedTextColor);
		else if (control == app.alarmText) SetTextColor(dc, PrimaryTextColor);
		else SetTextColor(dc, MutedTextColor);
		static HBRUSH panelBrush = CreateSolidBrush(PanelColor);
		return reinterpret_cast<LRESULT>(panelBrush);
	}
	case WM_CTLCOLOREDIT:
	{
		HDC dc = reinterpret_cast<HDC>(wParam);
		SetTextColor(dc, PrimaryTextColor);
		SetBkColor(dc, PanelColor);
		static HBRUSH editBrush = CreateSolidBrush(PanelColor);
		return reinterpret_cast<LRESULT>(editBrush);
	}
	case WM_CTLCOLORLISTBOX:
	{
		HDC dc = reinterpret_cast<HDC>(wParam);
		SetTextColor(dc, PrimaryTextColor);
		SetBkColor(dc, PanelColor);
		static HBRUSH comboBrush = CreateSolidBrush(PanelColor);
		return reinterpret_cast<LRESULT>(comboBrush);
	}
	case WM_ERASEBKGND:
		return 1;
	case WM_PAINT:
	{
		PAINTSTRUCT paint{};
		HDC dc = BeginPaint(window, &paint);
		RECT client{};
		GetClientRect(window, &client);
		HBRUSH background = CreateSolidBrush(BackgroundColor);
		FillRect(dc, &client, background);
		DeleteObject(background);

		RECT panel{ 16, 12, client.right - 16, client.bottom - 12 };
		HBRUSH card = CreateSolidBrush(PanelColor);
		HPEN outline = CreatePen(PS_SOLID, 1, DividerColor);
		HGDIOBJ previousBrush = SelectObject(dc, card);
		HGDIOBJ previousPen = SelectObject(dc, outline);
		RoundRect(dc, panel.left, panel.top, panel.right, panel.bottom, 18, 18);
		SelectObject(dc, previousBrush);
		SelectObject(dc, previousPen);
		DeleteObject(card);
		DeleteObject(outline);

		RECT accent{ panel.left + 28, panel.top + 1, panel.right - 28, panel.top + 4 };
		HBRUSH accentBrush = CreateSolidBrush(AccentColor);
		FillRect(dc, &accent, accentBrush);
		DeleteObject(accentBrush);
		EndPaint(window, &paint);
		return 0;
	}
	case WM_DESTROY:
		KillTimer(window, ClockTimerId);
		stopAlarmSound();
		if (app.clockFont) DeleteObject(app.clockFont);
		if (app.titleFont) DeleteObject(app.titleFont);
		if (app.bodyFont) DeleteObject(app.bodyFont);
		if (app.inputFont) DeleteObject(app.inputFont);
		PostQuitMessage(0);
		return 0;
	}
	return DefWindowProcW(window, message, wParam, lParam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand)
{
	SetProcessDPIAware();
	WNDCLASSEXW windowClass{};
	windowClass.cbSize = sizeof(windowClass);
	windowClass.lpfnWndProc = WindowProcedure;
	windowClass.hInstance = instance;
	windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
	windowClass.hbrBackground = CreateSolidBrush(BackgroundColor);
	windowClass.lpszClassName = WindowClassName;
	windowClass.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
	windowClass.hIconSm = windowClass.hIcon;
	if (!RegisterClassExW(&windowClass))
	{
		MessageBoxW(nullptr, L"Could not register the alarm clock window.", L"Alarm Clock", MB_ICONERROR);
		return 1;
	}

	HWND window = CreateWindowExW(0, WindowClassName, L"Digital Alarm Clock",
		WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT, 620, 620,
		nullptr, nullptr, instance, nullptr);
	if (!window)
	{
		MessageBoxW(nullptr, L"Could not create the alarm clock window.", L"Alarm Clock", MB_ICONERROR);
		return 1;
	}

	ShowWindow(window, showCommand);
	UpdateWindow(window);
	MSG message{};
	while (GetMessageW(&message, nullptr, 0, 0) > 0)
	{
		TranslateMessage(&message);
		DispatchMessageW(&message);
	}
	return static_cast<int>(message.wParam);
}
