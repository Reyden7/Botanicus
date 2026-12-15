---
name: ue-git
description: "Diagnostiquer les branches, worktrees, diffs ou livraisons Git de Botanicus ; opérations Git mutantes uniquement sur demande explicite."
---

# Dépôt et worktrees
1. Identifier le dépôt courant (`git rev-parse --show-toplevel`), la branche, le statut et les worktrees (`git worktree list`). Utiliser RTK pour les commandes prises en charge.
2. Comparer le dépôt actif au dépôt officiel indiqué dans `AGENTS.md`. Identifier les modifications préexistantes et les fichiers de la tâche ; éviter tout écrasement ou transfert automatique.
3. Pour une livraison ou un conflit, inspecter uniquement le diff, les commits et les chemins nécessaires. Distinguer modifications présentes dans le worktree actif, dans le principal et dans l'historique distant réellement vérifié.
4. Sans demande explicite, rester en lecture seule côté Git : pas de stage, commit, push, stash, checkout, branche ou intégration. Ne jamais utiliser un reset/clean destructeur pour résoudre une ambiguïté.
5. Si une opération est demandée, limiter son périmètre et signaler les conflits/risques avant toute action destructive. Fournir branche, worktree et état final vérifiés.
