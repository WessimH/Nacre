# Nacre · règles permanentes du dépôt

- Commencer chaque intervention par git status --short --branch, consulter les commits récents et respecter les changements locaux. En cas de conflit, préserver le travail de l’utilisateur.
- Toujours versionner les sources, scripts FL, ressources requises, tests, guides et outils de fabrication dans Git. Exclure les builds, SDK, caches, exports régénérables, secrets et samples personnels.
- Garder main stable. Créer une branche feature/<sujet>, fix/<sujet> ou release/<version> avant de modifier le projet. Découper les changements en commits cohérents et explicites. Inspecter le diff et tester avant intégration.
- Fusionner via git merge --no-ff dans main une fois la fonctionnalité vérifiée. Conserver les branches et taguer les versions livrées vMAJEUR.MINEUR.CORRECTIF avec une annotation. Vérifier le statut final et indiquer les tests et limites.
- Ne pas réécrire l’historique, pousser ni publier sans demande explicite. Le dépôt est local par défaut. Sur le bac à sable Windows avec une erreur de propriétaire, utiliser git -c safe.directory=<chemin absolu du dépôt actuel> uniquement pour ce dépôt.
- Conserver les identifiants VST et UpgradeCode pour les mises à jour. Tester la migration, les deux modes exclusifs, le MIDI, le son et les scripts. Ne jamais fermer ni modifier une session FL Studio de l’utilisateur pour un test.
