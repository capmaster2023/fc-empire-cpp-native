#!/data/data/com.termux/files/usr/bin/bash
set -e
pkg update -y
pkg install -y git gh unzip

REPO="fc-empire-cpp-native"
WORK="$HOME/$REPO"
cd "$WORK"

git init
git branch -M main
git add .
git commit -m "Restore purple Android design with C++ core" || true
OWNER="$(gh api user -q .login)"

if git remote get-url origin >/dev/null 2>&1; then
  git remote set-url origin "https://github.com/$OWNER/$REPO.git"
else
  git remote add origin "https://github.com/$OWNER/$REPO.git"
fi

gh repo view "$OWNER/$REPO" >/dev/null 2>&1 || gh repo create "$OWNER/$REPO" --public --source=. --remote=origin

git push -u origin main --force

echo "Repo: https://github.com/$OWNER/$REPO"
echo "APK: Actions > Build Native C++ APK > artifact apk-debug"
