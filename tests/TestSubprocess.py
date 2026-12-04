"""Keep Windows QA hosts hidden; use normal child startup on POSIX."""
import os
import subprocess


def hidden_startup():
    if os.name != 'nt':
        return None
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    return startup
