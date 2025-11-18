@echo off
setlocal

echo ========================================
echo 📦 AUTO COMMIT & PUSH TO GITHUB
echo ========================================

:: 1. Add semua file
echo ➕ Adding files...
git add . >nul 2>&1

:: 2. Commit dengan timestamp
echo 💾 Committing...
git commit -m "Update: %DATE% %TIME%" >nul 2>&1

:: 3. Cek nama branch otomatis
git branch | findstr "*" > temp.txt
set /p branch=<temp.txt
set branch=%branch:* =%
del temp.txt >nul 2>&1

:: 4. Push ke branch yang sesuai
echo 🚀 Pushing to branch '%branch%'...
git push -u origin %branch% 2>&1

:: 5. Cek hasil
if %errorlevel% == 0 (
    echo ✅ SUCCESS! Code sudah di-upload ke GitHub
) else (
    echo ❌ FAILED! Cek error di atas
    echo    Pastikan:
    echo    - Sudah login GitHub
    echo    - Punya Personal Access Token (PAT)
    echo    - Remote URL sudah benar
)

echo ========================================
timeout /t 5

endlocal