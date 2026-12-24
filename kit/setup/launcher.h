/* The GUI still starts normally without either of the launcher flags. */
static int launcher_error(const char *message, int code) {
	DWORD written;
	WriteFile(GetStdHandle(STD_ERROR_HANDLE), message, (DWORD)strlen(message), &written, NULL);
	return code;
}

static int launcher_run(const wchar_t *tail, int argc, wchar_t **argv) {
	static wchar_t program[32768], command[32768], data[32768], cwd[32768];
	DWORD length = GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", data, 32768);
	if (!length || length >= 32000)
		return launcher_error("Missing or invalid RECOMPLAUNCHER_DATA.\n", 2);

	BOOL prepare = !wcscmp(argv[1], L"--prepare");
	if (prepare) {
		const wchar_t *home = NULL;
		for (int i = 2; i < argc; ++i) {
			if (!wcsncmp(argv[i], L"--nativ=", 8)) home = argv[i] + 8;
		}
		if (!home || !*home || wcslen(home) > 32000)
			return launcher_error("wrong-input nativ Choose Project Nativ v0.1.6.\n", 2);
		length = GetModuleFileNameW(NULL, cwd, 32768);
		wchar_t *separator = length && length < 32768 ? wcsrchr(cwd, L'\\') : NULL;
		if (!separator) return launcher_error("Choose a shorter installation path.\n", 2);
		*separator = 0;
		swprintf(program, 32768, L"%ls\\python\\python.exe", home);
		if (swprintf(command, 32768, L"\"%ls\" -B -u -X utf8 \"kit\\launcher.py\" %ls", program, tail) < 0)
			return launcher_error("Choose shorter paths.\n", 2);
	} else {
		swprintf(cwd, 32768, L"%ls\\game", data);
		swprintf(program, 32768, L"%ls\\.ready", cwd);
		if (GetFileAttributesW(program) == INVALID_FILE_ATTRIBUTES)
			return launcher_error("Run Easy Setup before playing.\n", 72);
		swprintf(program, 32768, L"%ls\\TalesOfInnocenceR.exe", cwd);
		swprintf(command, 32768, L"\"%ls\"", program);
	}
	STARTUPINFOW si = { .cb = sizeof si };
	if (prepare) {
		si.dwFlags = STARTF_USESTDHANDLES;
		si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
		si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
		si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
	}
	/* The game's Restart button ends it with code 42: it is started again here, so RecompLauncher keeps the session.
	 * RECOMP_RELAUNCH tells the game so (without it, as under an older play program, the button stays hidden). */
	if (!prepare) SetEnvironmentVariableW(L"RECOMP_RELAUNCH", L"1");
	PROCESS_INFORMATION pi;
	DWORD result;
	do {
		if (!CreateProcessW(program, command, NULL, NULL, prepare, CREATE_NO_WINDOW, NULL, cwd, &si, &pi)) {
			return prepare ? launcher_error("wrong-input nativ Choose the Windows package with bundled Python.\n", 2)
			               : launcher_error("Run Easy Setup before playing.\n", 72);
		}
		WaitForSingleObject(pi.hProcess, INFINITE);
		result = 1;
		GetExitCodeProcess(pi.hProcess, &result);
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
	} while (!prepare && result == 42);
	return (int)result;
}
