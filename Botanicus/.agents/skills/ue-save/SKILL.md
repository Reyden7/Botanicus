---
name: ue-save
description: "Modifier ou déboguer les sauvegardes, restaurations, versions de sauvegarde et états persistants de Botanicus. Pas pour un état purement temporaire."
---

# Persistance du monde et des joueurs
1. Lire les sections sauvegarde et mécanique concernée dans `GAMEPLAY_INDEX.md`. Examiner `Save/BotanicusWorldSaveGame.h`, les chemins de capture/restauration dans `BotanicusGameMode` et les acteurs concernés.
2. Identifier les identifiants stables, la clé joueur, les valeurs par défaut et la version actuelle. Déterminer ce qui doit être capturé et à quel moment l'état est restauré.
3. Maintenir la compatibilité des anciennes sauvegardes : valeurs par défaut cohérentes et migration ciblée uniquement si nécessaire. Éviter une modification de format non justifiée.
4. Vérifier l'ordre de restauration, les références d'acteurs, les doublons, les états invalides et la cohérence avec la réplication. Ne jamais écraser une sauvegarde réelle pour un test.
5. Valider par un aller-retour capture/restauration isolé, si possible avec une sauvegarde de test et un ancien format pertinent. Indiquer clairement les limites de validation.
