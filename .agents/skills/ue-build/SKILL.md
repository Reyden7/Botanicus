---
name: ue-build
description: "Compiler Botanicus ou diagnostiquer une erreur UBT, UHT, linker ou test automatisé UE. Pas pour une simple recherche de code."
---

# Compilation et validation Unreal
1. Identifier le worktree et le `.uproject` actifs ; vérifier la cible et la version UE réellement utilisées. Réutiliser les scripts de compilation du projet si disponibles.
2. Pour une erreur existante, extraire d'abord la première erreur causale et son contexte immédiat ; ne pas relancer une compilation uniquement pour reproduire un log disponible.
3. Si nécessaire, compiler uniquement `BotanicusEditor Win64 Development` (adapter si une autre cible est demandée). Exemple PowerShell pour l'installation UE 5.8 connue, après vérification des chemins :
   ```powershell
   & "C:/Program Files/Epic Games/UE_5.8/Engine/Build/BatchFiles/Build.bat" BotanicusEditor Win64 Development "-Project=$ProjectFile" -WaitMutex
   ```
   `$ProjectFile` désigne le chemin absolu du `.uproject` actif. Si Live Coding ou un verrou empêche la compilation, signaler le blocage ; ne pas fermer l'éditeur de force.
4. Garder la sortie complète accessible localement si besoin ; transmettre seulement les erreurs pertinentes, le code de retour et le résultat. Utiliser RTK si adapté. Corriger la cause et relancer une seule validation utile, puis réévaluer.
5. Un diagnostic clangd n'est pas une compilation UBT. Ne pas nettoyer `Intermediate`, effectuer un rebuild complet, packager ou lancer un PIE sans justification.
