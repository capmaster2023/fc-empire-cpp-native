# FC Empire C++ Native

Version native Android avec coeur C++ et interface Android native inspirée de l'ancien design violet.

## Ce qui est dedans

- Coeur C++ / NDK / CMake
- Lecture directe des fichiers `.dat` dans `app/src/main/assets/db`
- Interface Android native, pas WebView, pas Capacitor
- Design violet / cartes / boutons arrondis proche de l'ancienne version
- Navigation : menu départ, propriétaire, continent, pays, championnat, club
- Propriétaire riche jusqu'à 2 Md€
- Sections : Centre de formation, Finance, Scouting, Centre de développement
- Workflow GitHub Actions pour compiler l'APK

## Compiler

Sur GitHub, le workflow `.github/workflows/build-apk.yml` compile l'APK debug.

Sur Termux :

```sh
cd ~/fc-empire-cpp-native
bash push_to_github_termux.sh
```

L'APK sera dans GitHub Actions > Build Native C++ APK > artifact `apk-debug`.
