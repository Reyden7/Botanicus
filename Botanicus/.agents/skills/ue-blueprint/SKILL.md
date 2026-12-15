---
name: ue-blueprint
description: "Inspecter ou modifier un Blueprint, un asset Unreal, ses composants, références ou paramètres via les outils UE. Pas pour une modification exclusivement C++."
---

# Blueprints et assets
1. Identifier le package `/Game/...` ou l'asset exact et son type. Vérifier la disponibilité réelle d'Unreal MCP ou des scripts éditeur existants ; ne pas inventer d'outil ou de commande MCP.
2. Lire uniquement les propriétés, composants, graphes ou références utiles. Vérifier si la valeur est héritée du C++, d'un Blueprint parent, d'un défaut de classe ou d'une instance placée.
3. Modifier via l'API éditeur appropriée ; préserver les noms, références, hiérarchie et paramètres non concernés. Ne jamais éditer un `.uasset` comme du texte.
4. Compiler le Blueprint si nécessaire et enregistrer uniquement les packages intentionnellement modifiés. Ne pas écraser les modifications ouvertes de l'utilisateur ni sauvegarder tout le projet.
5. Vérifier les propriétés et références après modification. Si aucune interface fiable n'est disponible, fournir une procédure manuelle précise au lieu de prétendre avoir modifié l'asset.
