// CMakeProject1.cpp : Defines the entry point for the application.
//

#include "CMakeProject1.h"

#include <chrono>
#include <cmath>
#include <conio.h>
#include <cstdint>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <windows.h>
#include <mmsystem.h>

namespace
{
	std::string formatTime(const std::tm& time)
	{
		const int hour = time.tm_hour % 12 == 0 ? 12 : time.tm_hour % 12;
		std::ostringstream output;
		output << std::setfill('0') << std::setw(2) << hour << ':'
			<< std::setw(2) << time.tm_min << (time.tm_hour < 12 ? " AM" : " PM");
		return output.str();
	}

	std::string formatDuration(std::chrono::seconds duration)
	{
		const auto total = duration.count();
		const auto hours = total / 3600;
		const auto minutes = (total % 3600) / 60;
		const auto seconds = total % 60;
		std::ostringstream output;
		output << std::setfill('0') << std::setw(2) << hours << ':'
			<< std::setw(2) << minutes << ':' << std::setw(2) << seconds;
		return output.str();
	}

	bool enableVirtualTerminal()
	{
		const HANDLE console = GetStdHandle(STD_OUTPUT_HANDLE);
		DWORD mode = 0;
		return console != INVALID_HANDLE_VALUE && GetConsoleMode(console, &mode) != 0 &&
			SetConsoleMode(console, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
	}

	bool writeAt(int column, int row, const std::string& text)
	{
		const HANDLE console = GetStdHandle(STD_OUTPUT_HANDLE);
		const COORD position{ static_cast<SHORT>(column), static_cast<SHORT>(row) };
		if (console == INVALID_HANDLE_VALUE || !SetConsoleCursorPosition(console, position))
		{
			return false;
		}

		std::cout << text << std::flush;
		return static_cast<bool>(std::cout);
	}

	bool parseTimeDigits(const char* digits, int minimum, int maximum, int& value)
	{
		std::string entered;
		for (int index = 0; index < 2; ++index)
		{
			if (digits[index] != '_') entered.push_back(digits[index]);
		}
		if (entered.empty()) return false;

		value = std::stoi(entered);
		return value >= minimum && value <= maximum;
	}

	bool readAlarmTime(bool supportsAnsi, int& hours, int& minutes, bool& isPm)
	{
		if (supportsAnsi)
		{
			std::cout << "\x1b[2J\x1b[H\x1b[36;1m";
		}
		else
		{
			system("cls");
		}

		std::cout << "+----------------------------------------------------------+\n"
			<< "|                    DIGITAL ALARM CLOCK                  |\n"
			<< "+----------------------------------------------------------+\n\n"
			<< "  Set an alarm (12-hour format):\n"
			<< "  Alarm time: __:__ [AM]\n\n"
			<< "  Type digits left to right; Enter accepts a one-digit field.\n"
			<< "  Left/Right moves, Backspace clears, Up/Down selects AM/PM.\n"
			<< "  Press Enter on AM/PM to confirm, or Esc to cancel.\n";
		if (supportsAnsi) std::cout << "\x1b[0m";
		std::cout << std::flush;

		char digits[4] = { '_', '_', '_', '_' };
		const int columns[4] = { 14, 15, 17, 18 };
		int position = 0;
		bool choosingPeriod = false;
		isPm = false;

		while (true)
		{
			if (!writeAt(14, 5, std::string{ digits[0], digits[1] }) ||
				!writeAt(17, 5, std::string{ digits[2], digits[3] }) ||
				!writeAt(21, 5, isPm ? "PM" : "AM"))
			{
				return false;
			}

			const HANDLE console = GetStdHandle(STD_OUTPUT_HANDLE);
			const COORD cursor = choosingPeriod
				? COORD{ 21, 5 }
				: COORD{ static_cast<SHORT>(columns[position]), 5 };
			if (console == INVALID_HANDLE_VALUE || !SetConsoleCursorPosition(console, cursor)) return false;

			const int key = _getch();
			if (key == 27) return false;
			if (key == 0 || key == 224)
			{
				const int arrow = _getch();
				if (arrow == 75)
				{
					if (choosingPeriod)
					{
						choosingPeriod = false;
						position = 3;
					}
					else if (position > 0)
					{
						--position;
					}
				}
				else if (arrow == 77)
				{
					if (choosingPeriod)
					{
						position = 0;
					}
					else if (position < 3)
					{
						++position;
					}
					else
					{
						choosingPeriod = true;
					}
				}
				else if (arrow == 72 || arrow == 80)
				{
					isPm = !isPm;
				}
				continue;
			}

			if (key == 8 || key == 127)
			{
				if (!choosingPeriod)
				{
					digits[position] = '_';
					if (!writeAt(2, 9, std::string(55, ' '))) return false;
				}
				continue;
			}

			if (key >= '0' && key <= '9' && !choosingPeriod)
			{
				digits[position] = static_cast<char>(key);
				if (!writeAt(2, 9, std::string(55, ' '))) return false;
				if (position < 3)
				{
					++position;
					if (position == 2 && digits[0] != '_' && digits[1] != '_')
					{
						int hourValue = 0;
						if (!parseTimeDigits(digits, 1, 12, hourValue))
						{
							if (!writeAt(2, 9, "Hour must be between 1 and 12.")) return false;
							std::this_thread::sleep_for(std::chrono::milliseconds(900));
							if (!writeAt(2, 9, std::string(55, ' '))) return false;
							position = 0;
							digits[0] = digits[1] = '_';
						}
					}
				}
				else
				{
					choosingPeriod = true;
				}
				continue;
			}

			if (key == 13)
			{
				if (choosingPeriod)
				{
					if (!parseTimeDigits(digits, 1, 12, hours))
					{
						if (!writeAt(2, 9, "Enter an hour from 1 to 12.")) return false;
						choosingPeriod = false;
						position = 0;
						continue;
					}
					if (!parseTimeDigits(digits + 2, 0, 59, minutes))
					{
						if (!writeAt(2, 9, "Enter minutes from 0 to 59.")) return false;
						choosingPeriod = false;
						position = 2;
						continue;
					}
					return true;
				}

				if (position < 2)
				{
					if (!parseTimeDigits(digits, 1, 12, hours))
					{
						if (!writeAt(2, 9, "Enter an hour from 1 to 12.")) return false;
						continue;
					}
					position = 2;
				}
				else if (position < 4)
				{
					if (!parseTimeDigits(digits + 2, 0, 59, minutes))
					{
						if (!writeAt(2, 9, "Enter minutes from 0 to 59.")) return false;
						continue;
					}
					choosingPeriod = true;
				}
			}
		}
	}

	bool renderClock(bool supportsAnsi, const std::string& currentTime, 
		const std::string& alarmTime, const std::string& remaining)
	{
		static bool frameDrawn = false;
		if (!frameDrawn)
		{
			if (supportsAnsi)
			{
				std::cout << "\x1b[2J\x1b[H\x1b[36;1m";
			}
			else
			{
				system("cls");
			}

			std::cout << "+----------------------------------------------------------+\n"
				<< "|                    DIGITAL ALARM CLOCK                  |\n"
				<< "+----------------------------------------------------------+\n\n"
				<< "                      " << std::string(8, ' ') << "\n\n"
				<< "  Alarm:       " << alarmTime << "\n"
				<< "  Time until:  " << std::string(8, ' ') << "\n\n"
				<< "  Press Q to quit. The alarm will sound automatically.\n";

			if (supportsAnsi)
			{
				std::cout << "\x1b[0m";
			}
			if (!std::cout)
			{
				return false;
			}
			frameDrawn = true;
		}

		return writeAt(22, 4, currentTime + "   ") &&
			writeAt(14, 7, remaining);
	}

	enum class AlarmResult
	{
		Continue,
		Stopped,
		Quit,
		AudioError
	};

	AlarmResult checkAlarmKey()
	{
		if (!_kbhit()) return AlarmResult::Continue;
		const int key = _getch();
		if (key == 0 || key == 224)
		{
			_getch();
			return AlarmResult::Continue;
		}
		if (key == 's' || key == 'S') return AlarmResult::Stopped;
		if (key == 'q' || key == 'Q') return AlarmResult::Quit;
		return AlarmResult::Continue;
	}

	std::vector<std::int16_t> makeAlarmSamples()
	{
		constexpr std::uint32_t sampleRate = 22050;
		constexpr std::uint32_t sampleCount = sampleRate * 7 / 10;
		std::vector<std::int16_t> samples(sampleCount);
		for (std::uint32_t sample = 0; sample < sampleCount; ++sample)
		{
			const double time = static_cast<double>(sample) / sampleRate;
			double frequency = 0.0;
			if (time < 0.15) frequency = 880.0;
			else if (time >= 0.22 && time < 0.37) frequency = 660.0;
			samples[sample] = static_cast<std::int16_t>(frequency == 0.0 ? 0 :
				7000.0 * std::sin(6.283185307179586 * frequency * time));
		}
		return samples;
	}

	bool stopWaveOutput(HWAVEOUT output, WAVEHDR& header, bool headerPrepared)
	{
		bool stopped = waveOutReset(output) == MMSYSERR_NOERROR;
		if (!stopped)
		{
			stopped = waveOutReset(output) == MMSYSERR_NOERROR;
		}

		if (headerPrepared)
		{
			MMRESULT unprepareResult = waveOutUnprepareHeader(output, &header, sizeof(header));
			if (unprepareResult != MMSYSERR_NOERROR)
			{
				waveOutReset(output);
				unprepareResult = waveOutUnprepareHeader(output, &header, sizeof(header));
			}
			stopped = stopped && unprepareResult == MMSYSERR_NOERROR;
		}

		MMRESULT closeResult = waveOutClose(output);
		if (closeResult != MMSYSERR_NOERROR)
		{
			waveOutReset(output);
			if (headerPrepared && (header.dwFlags & WHDR_PREPARED) != 0)
			{
				waveOutUnprepareHeader(output, &header, sizeof(header));
			}
			closeResult = waveOutClose(output);
		}
		return closeResult == MMSYSERR_NOERROR && stopped;
	}

	AlarmResult soundAlarm(bool supportsAnsi)
	{
		if (supportsAnsi)
		{
			std::cout << "\x1b[2J\x1b[H\x1b[31;1m";
		}
		else
		{
			system("cls");
		}

		std::cout << "+----------------------------------------------------------+\n"
			<< "|                        ALARM!                            |\n"
			<< "+----------------------------------------------------------+\n\n"
			<< "          A repeating alarm tone is playing.\n"
			<< "          Press S to stop the alarm, or Q to quit.\n";
		if (supportsAnsi) std::cout << "\x1b[0m";
		std::cout << std::flush;

		constexpr DWORD sampleRate = 22050;
		std::vector<std::int16_t> samples = makeAlarmSamples();
		WAVEFORMATEX format{};
		format.wFormatTag = WAVE_FORMAT_PCM;
		format.nChannels = 1;
		format.nSamplesPerSec = sampleRate;
		format.wBitsPerSample = 16;
		format.nBlockAlign = format.nChannels * format.wBitsPerSample / 8;
		format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

		HWAVEOUT output = nullptr;
		if (waveOutOpen(&output, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
		{
			return AlarmResult::AudioError;
		}

		WAVEHDR header{};
		header.lpData = reinterpret_cast<LPSTR>(samples.data());
		header.dwBufferLength = static_cast<DWORD>(samples.size() * sizeof(std::int16_t));
		header.dwFlags = WHDR_BEGINLOOP | WHDR_ENDLOOP;
		header.dwLoops = 0xffffffff;
		if (waveOutPrepareHeader(output, &header, sizeof(header)) != MMSYSERR_NOERROR)
		{
			waveOutClose(output);
			return AlarmResult::AudioError;
		}

		if (waveOutWrite(output, &header, sizeof(header)) != MMSYSERR_NOERROR)
		{
			stopWaveOutput(output, header, true);
			return AlarmResult::AudioError;
		}

		AlarmResult result = AlarmResult::Continue;
		while (result == AlarmResult::Continue)
		{
			result = checkAlarmKey();
			if (result == AlarmResult::Continue)
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(20));
			}
		}

		if (!stopWaveOutput(output, header, true)) return AlarmResult::AudioError;
		return result;
	}
}

int main()
{
	int hours = 0;
	int minutes = 0;
	bool isPm = false;
	const bool supportsAnsi = enableVirtualTerminal();
	if (!readAlarmTime(supportsAnsi, hours, minutes, isPm))
	{
		std::cout << "\nAlarm setup canceled.\n";
		return 0;
	}

	std::ostringstream alarmLabel;
	alarmLabel << std::setfill('0') << std::setw(2) << hours << ':'
		<< std::setw(2) << minutes << (isPm ? " PM" : " AM");
	const std::string alarmDisplay = alarmLabel.str();

	const std::time_t now = std::time(nullptr);
	std::tm alarmCalendar{};
	if (localtime_s(&alarmCalendar, &now) != 0)
	{
		std::cerr << "Could not determine the local time.\n";
		return 1;
	}
	alarmCalendar.tm_hour = (hours % 12) + (isPm ? 12 : 0);
	alarmCalendar.tm_min = minutes;
	alarmCalendar.tm_sec = 0;
	alarmCalendar.tm_isdst = -1;
	std::time_t alarmAt = std::mktime(&alarmCalendar);
	if (alarmAt == -1)
	{
		std::cerr << "Could not schedule the alarm.\n";
		return 1;
	}
	if (alarmAt < now)
	{
		++alarmCalendar.tm_mday;
		alarmAt = std::mktime(&alarmCalendar);
		if (alarmAt == -1)
		{
			std::cerr << "Could not schedule the alarm for the next day.\n";
			return 1;
		}
	}

	std::time_t lastRendered = -1;
	while (true)
	{
		const std::time_t current = std::time(nullptr);
		if (current >= alarmAt)
		{
			const AlarmResult result = soundAlarm(supportsAnsi);
			if (result == AlarmResult::AudioError)
			{
				std::cerr << "\nWindows could not play the alarm tone.\n";
				return 1;
			}
			if (result == AlarmResult::Quit)
			{
				std::cout << "\nClock closed.\n";
				return 0;
			}
			std::cout << "\nAlarm stopped. Goodbye.\n";
			return 0;
		}

		std::tm localTime{};
		if (localtime_s(&localTime, &current) != 0)
		{
			std::cerr << "Could not read the local time.\n";
			return 1;
		}
		if (current != lastRendered)
		{
			if (!renderClock(supportsAnsi, formatTime(localTime), alarmDisplay,
				formatDuration(std::chrono::seconds(alarmAt - current))))
			{
				std::cerr << "Could not update the clock display.\n";
				return 1;
			}
			lastRendered = current;
		}

		if (_kbhit())
		{
			const int key = _getch();
			if (key == 'q' || key == 'Q')
			{
				std::cout << "\nClock closed.\n";
				return 0;
			}
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
	}
}
