---
name: ue-gameplay
description: "Modifier une mécanique C++ existante de Botanicus : culture, chasse, livraison, boutique, visiteurs, progression ou inventaire. Pas pour une compilation seule."
---

# Mécaniques de gameplay
1. Chercher le titre correspondant dans `GAMEPLAY_INDEX.md` à côté du `.uproject`. Les sources de l'index sont relatives à `Source/Botanicus/`. Lire uniquement les sections utiles.
2. Confirmer les symboles dans le code actif. Partir d'une action utilisateur ou d'un événement, suivre son chemin jusqu'au propriétaire de l'état et identifier les dépendances directes.
3. Définir les conditions d'entrée, changements d'état et résultat observable. Réutiliser les catalogues, composants et paramètres existants avant d'ajouter un nouveau système.
4. Appliquer le diff minimal. Vérifier les effets sur inventaire, économie, progression, sauvegarde et réplication uniquement s'ils sont concernés. Ne charger les skills spécialisés que si nécessaire.
5. Contrôler le chemin nominal et les cas limites pertinents (action invalide, répétée, ressource insuffisante, annulation). Mettre à jour uniquement l'entrée affectée de l'index si les points d'entrée ou dépendances changent.
