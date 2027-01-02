# Index gameplay — Botanicus

Index du gameplay C++ et de la configuration. Chemins de sources depuis `Source/Botanicus/`.

## Personnage et déplacements

Le personnage gère déplacement, saut, sprint et accroupissement, avec les contraintes de portage.
- **Sources** `BotanicusCharacter.cpp`, `BotanicusPlayerController.cpp`.
- **Symboles** `ABotanicusCharacter::SetupPlayerInputComponent`, `ToggleCrouching`, `SetSprinting`, `CanJumpInternal_Implementation`, `ApplyCarryMovementMultiplier`, `ABotanicusPlayerController::SetupInputComponent`.
- **Dépendances** Enhanced Input, composant de déplacement Unreal, `ABotanicusLargeEquipmentActor` pour le portage.
- **Réseau** `ServerSetSprinting` et réplication de paramètres de déplacement et de portage.

## Interactions et surbrillance

La visée choisit une cible interactive pour le HUD et la surbrillance.
- **Sources** `Interaction/BotanicusInteractionComponent.cpp`, `Interaction/BotanicusInteractionHighlightComponent.cpp`, `BotanicusCharacterInteractions.cpp`.
- **Symboles** `IBotanicusInteractable`, `UBotanicusInteractionComponent::RefreshFocus`, `TraceForInteractable`, `TryInteract`, `IsServerInteractionValid`, `UBotanicusInteractionHighlightComponent::ApplyPostProcess`.
- **Dépendances** Acteurs interactifs, `UBotanicusInteractionHighlightSettings`, widget de cible, `ABotanicusCameraManager::UpdateCamera`.
- **Réseau** Focus et surbrillance locaux. Cible vérifiée par `ServerTryInteract`.

## Inventaire et hotbar

La barre rapide stocke et équipe les objets avec leur état par slot.
- **Sources** `QuickBar/BotanicusQuickBarComponent.h`, `BotanicusCharacterHeldItems.cpp`, `UI/BotanicusQuickBarWidget.cpp`.
- **Symboles** `FBotanicusQuickBarSlot`, `UBotanicusQuickBarComponent::AddItem`, `SetSlotItem`, `ClearSlot`, `GetSelectedSlot`.
- **Dépendances** `UBotanicusItemCatalogSubsystem`, contrôleur, personnage et widget.
- **Réseau / sauvegarde** `Slots` et `SelectedSlotIndex` sont répliqués au propriétaire. `FBotanicusSavedPlayerInventory` et `ABotanicusGameMode` gèrent la restauration par joueur.

## Placement et transport d’objets

Le placement combine aperçu local, supports compatibles et portage coopératif. Au contact avec le sol, une pose confirmée déclenche un nuage de poussière dimensionné selon l’objet. `ResolvePotStackPlacement` emboîte les pots vides d’un même modèle. Les liens de la pile sont restaurés avec les objets du monde.
- **Sources** `BotanicusPlayerControllerFurniturePlacement.cpp`, `Delivery/BotanicusPlaceableItemActor.cpp`, `Delivery/BotanicusLargeEquipmentActor.cpp`, `Building/BotanicusPlacementSurfaceComponent.cpp`.
- **Symboles** `ABotanicusPlayerController::BeginWorldItemMove`, `ResolveFurniturePlacement`, `ABotanicusPlaceableItemActor::ConfigureAsLocalPreview`, `ABotanicusLargeEquipmentActor::BeginCooperativeHold`, `ConfirmPlacement`, `UBotanicusPlacementSurfaceComponent::GetSupportedItems`.
- **Dépendances** Catalogue d’objets, slots de rangement, plans de travail, volume de placement et personnage porteur.
- **Réseau / sauvegarde** Placement serveur, porteurs répliqués, persistance via `FBotanicusSavedWorldItem`.

## Plantation et terreau

Les pots et jardinières reçoivent du terreau puis une graine compatible dans le slot visé.
- **Sources** `Growing/BotanicusPlantPotActor.cpp`, `Growing/BotanicusMultiPlantPotActor.cpp`, `BotanicusPlayerControllerSoilStack.cpp`.
- **Symboles** `ABotanicusPlantPotActor::BeginPrimaryUse`, `UpdatePrimaryUse`, `IsSoilFull`, `ABotanicusMultiPlantPotActor::ResolveAimedSlot`, `RestoreSoilLevels`, `ABotanicusPlayerController::PlaceSoilBags`.
- **Dépendances** Catalogues, hotbar, terreau par slot et visuel de remplissage.
- **Réseau / sauvegarde** `ServerBeginPlantPotAction`. Terreau et états de slots répliqués et sauvegardés.

## Arrosage et sources d’eau

Le seau se porte devant soi à deux mains et se vide en un clic sur une seule cible. Son niveau est visible dans le seau. L’eau part en une masse qui reprend le matériau cartoon de l’arrosoir. À l’impact, le son ponctuel du seau accompagne une gerbe de gouttelettes. La portée du lancer se règle par la visée et reste plafonnée à 3 m. Le contact avec la surface du terreau choisit la plante arrosée. L’arrosoir se recharge aux sources ou aux stations raccordées. Son filet cartoon tombe sous l’effet de la gravité. L’arrosoir suit l’inclinaison de la caméra en première personne. L’eau sort dans l’axe du bec. La portée est maximale à mi-inclinaison, tandis qu’un bec orienté vers le bas arrose près des pieds. La portée horizontale maximale depuis le bec se règle dans les valeurs par défaut de `BP_Item_WateringCan`, sous **Arrosage → Jet** (1,5 m par défaut). Le contact avec le terreau arrose la plante et le premier impact déclenche les éclaboussures. Le tuyau de la petite réserve se déroule au clic droit depuis le raccord jusqu’à la rive. L’embout tenu peut être lâché et repris sur place. Revenir sur un segment posé rembobine le trajet. Le serveur contrôle les collisions et sauvegarde le trajet, raccordé ou non. Les courbes respectent les obstacles et les renflements suivent le même tracé. Chaque renflement ajoute de l’eau à son arrivée dans la cuve. L’aspiration s’arrête quand la cuve est pleine et reprend quand de l’eau est puisée. Le vendeur révèle le puits fixe placé dans le niveau avec son transform d’origine. Un acteur `ABotanicusShopWell` ou le maillage statique du puits suffit pour définir sa position. Si le niveau ne contient aucun puits, il est installé près de la plateforme de livraison. Au puits, le seau s’accroche avec E et se remplit en maintenant la manivelle. La surface d’eau suit le seau suspendu dès le remplissage au fond.
- **Sources** `BotanicusPlayerControllerBucket.cpp`, `Growing/BotanicusBucketPresentation.cpp`, `Growing/BotanicusBucketSurface.cpp`, `Growing/BotanicusWateringCanFlow.cpp`, `Growing/BotanicusWaterSource.cpp`, `Visuals/BotanicusPotSoilVisualActor.cpp`, `Visuals/BotanicusWateringJuice.cpp`, `Visuals/BotanicusBucketWaterJuice.cpp`, `Growing/BotanicusWateringCanActor.cpp`, `Growing/BotanicusWaterReserveActor.cpp`, `Growing/BotanicusWaterReserveHose.cpp`, `Growing/BotanicusWaterReserveFlow.cpp`, `BotanicusPlayerControllerWaterSources.cpp`, `BotanicusPlayerControllerRefill.cpp`.
- **Symboles** `ABotanicusWateringCanActor::ConsumeWater`, `AddWater`, `ABotanicusWaterReserveActor::RequestFaucet`, `WithdrawStoredWater`, `ABotanicusPlayerController::ServerFillContainerFromWaterSource`, `ServerConnectWaterHose`, `ServerSetRefillFaucet`.
- **Dépendances** Pots et jardinières, source d’eau et raccord au lac, visuel de réservoir, relais audio.
- **Réseau / sauvegarde** Niveaux, raccord et seau accroché répliqués et sauvegardés. Après rechargement, le seau accroché revient au crochet en haut avec son niveau d’eau sauvegardé.

## Croissance des plantes

La croissance dépend de l’espèce et des soins, qui conditionnent la récolte et sa qualité.
- **Sources** `Growing/BotanicusPlantPotActor.cpp`, `Growing/BotanicusMultiPlantPotActor.cpp`, `Growing/BotanicusPlantCatalog.h`, `Growing/BotanicusPlantSubsystem.cpp`.
- **Symboles** `FBotanicusPlantDefinition`, `UBotanicusPlantSubsystem::FindPlantByHarvestItem`, `ABotanicusPlantPotActor::Tick`, `GetGrowthProgress`, `GetQualityHarvestItemKey`, `CanHarvestWithInteractor`, `ABotanicusMultiPlantPotActor::CanHarvest`.
- **Dépendances** `UBotanicusPlantCatalog`, terreau, eau, conditions locales, maladies, outil de récolte et hotbar.
- **Réseau / sauvegarde** Simulation serveur. Croissance et soins repris via `RestoreGrowingState` ou l’état des slots de jardinière.

Une plante morte est noircie, courbée et signalée par une icône de tête de mort. Le clic gauche avec le multi-outil en mode pelle la jette et déclenche un nuage de cendre via le relais visuel. Le serveur vide l’emplacement et conserve le terreau.

## Rempotage

Un clic droit sur un pot de culture ou un emplacement de jardinière dépote la plante vivante, à tout stade de croissance. Un second clic droit la replante dans un emplacement compatible avec du terreau. La progression, les soins et les maladies suivent la plante. Une motte avec racines accompagne la plante portée et le dépotage déclenche une chute de terre via le relais visuel. Le transplantoir conserve ses interactions de récolte et de préparation à la vente.
- **Sources** `BotanicusPlayerController.cpp`, `Growing/BotanicusPlantCompatibility.cpp`, `Sales/BotanicusSalePotActor.cpp`.
- **Symboles** `ABotanicusPlayerController::TryContextTransplant`, `ServerUseGardenTrowelForTransplant`, `ResolveTransplantSlot`, `ExchangeTransplantPlant`, `RestoreCarriedTransplantState`.
- **Dépendances** Outil sélectionné, compatibilité plante/terreau, état du pot cible et éventuel passage au circuit de vente.
- **Réseau / sauvegarde** Action serveur. Plante portée sauvée dans `FBotanicusSavedPlayerInventory`.

## Maladies et parasites

Les pots calculent les affections liées aux conditions de culture et acceptent des traitements compatibles.
- **Sources** `Growing/BotanicusPlantCatalog.cpp`, `Growing/BotanicusPlantPotActor.cpp`, `Growing/BotanicusMultiPlantPotActor.cpp`.
- **Symboles** `FBotanicusPlantDiseaseState`, `FBotanicusPlantDiseaseSusceptibility`, `UpdateBotanicusPlantDiseaseState`, `ABotanicusPlantPotActor::TryApplyDiseaseTreatment`, `ABotanicusGameState::RegisterDiscoveredDisease`.
- **Dépendances** Exposition élémentaire, arrosage, humidité et lumière, objets de traitement, carnet.
- **Réseau / sauvegarde** Affections et découvertes partagées et sauvegardées dans les états des plants et `DiscoveredDiseaseKeys`.

## Conditions environnementales

Serres et appareils climatiques ajustent température, humidité et lumière autour des pots.
- **Sources** `Environment/BotanicusEnvironmentSubsystem.cpp`, `Environment/BotanicusClimateDeviceActor.cpp`, `Building/BotanicusElementalGreenhouseActor.h`.
- **Symboles** `UBotanicusEnvironmentSubsystem::GetEnvironmentAtLocation`, `ABotanicusClimateDeviceActor::GetEnvironmentDeltasAtLocation`, `SetClimateDevicePowerLevel`, `ABotanicusGreenhouseActor::SetEnvironmentValues`, `FBotanicusPlantEnvironmentRequirements`.
- **Dépendances** État extérieur du `GameState`, volumes des serres et appareils, exigences d’espèce et diagnostic UI.
- **Réseau / sauvegarde** Appareils et serres répliqués, sauvés et repris via `RestoreClimateDeviceState` et `RestoreGreenhouseState`.

## Plantes carnivores

Les carnivores se nourrissent, s’échappent et se récoltent, y compris via les contenants de vente.
- **Sources** `Growing/BotanicusPlantPotCarnivore.cpp`, `Growing/BotanicusCarnivoreMobile.cpp`, `Sales/BotanicusCommercialCarnivore.cpp`.
- **Symboles** `FBotanicusCarnivoreState`, `ABotanicusPlantPotActor::TryFeedPlant`, `AdvanceCarnivore`, `CanHarvestCarnivore`, `ABotanicusCarnivoreMobile::CanLandBite`, `ABotanicusCommercialCarnivore::Sync`.
- **Dépendances** Espèces, nourriture de chasse, pots et présentoirs de vente.
- **Réseau / sauvegarde** Nourrissage et évasion côté serveur, forme mobile répliquée et état sauvegardé par contenant.
- **Périmètre** Prototypes et blockouts dans `Growing/BotanicusCarnivorePrototype.h` et `Growing/BotanicusCarnivoreBlockout.h`.

## Chasse aux pigeons

Le lance-pierre, le fusil et le piège servent à capturer ou abattre les pigeons.
- **Sources** `Hunting/BotanicusPigeonHunting.cpp`, `Hunting/BotanicusHuntingProgressionActors.h`, `Hunting/BotanicusHuntingRifle.cpp`, `Hunting/BotanicusSlingshot.cpp`, `BotanicusPlayerControllerHuntingProgression.cpp`.
- **Symboles** `ABotanicusPigeonManager::SpawnPigeon`, `ABotanicusPigeon::TryStartHuntingFall`, `TryLandInTrap`, `ABotanicusPigeonTrap::CheckForPigeons`, `ABotanicusPlayerController::ServerFireStarterHuntingTool`, `ABotanicusGameMode::TryGrantCarnivoreRifle`.
- **Dépendances** Munitions, progression et nourriture pour carnivores. Impact sur le coursier via `ABotanicusDeliveryOrderManager::ResolveCourierShot`.
- **Réseau / sauvegarde** Chasse côté serveur. `CaptureHuntingState`, `RestoreHuntingState` et `HuntedPigeons` conservent les prises concernées.

## Commandes et livraisons d’approvisionnement

Le catalogue alimente la file d’approvisionnement en colis et en équipements de progression.
- **Sources** `BotanicusPlayerController.cpp`, `Delivery/BotanicusDeliveryZoneActor.cpp`, `Delivery/BotanicusDeliveryShip.cpp`, `Delivery/BotanicusDeliveryParcelActor.cpp`.
- **Symboles** `ABotanicusPlayerController::ServerPlaceCatalogOrder`, `CompleteCatalogOrder`, `ABotanicusDeliveryZoneActor::EnqueueOrder`, `ABotanicusDeliveryShip::StartDelivery`, `ABotanicusDeliveryParcelActor::InitializeParcel`.
- **Dépendances** Catalogue, fonds, niveaux des vendeurs et zone de livraison.
- **Réseau / sauvegarde** Achats serveur et colis répliqués. File d’achat dans `FBotanicusSavedPlayerEconomy`, colis restaurés par le `GameMode`.

## Commandes clients et expéditions Deliveroohrooh

Le coursier apporte des bons physiques et le drone expédie les plantes déposées.
- **Sources** `Deliveroohrooh/BotanicusDeliveryOrderManager.h`, `Deliveroohrooh/BotanicusDeliveryOrderActors.h`, `Deliveroohrooh/BotanicusDeliveryOrderShipment.cpp`, `Deliveroohrooh/BotanicusDeliveryOrderPersistence.cpp`.
- **Symboles** `ABotanicusDeliveryOrderManager::BuildOrder`, `CollectOrder`, `TryDisplayOrder`, `CollectValidOrderPlants`, `CompleteShipment`, `ABotanicusDeliveryOrderPaper::ReadOrder`, `ABotanicusDeliveryPickupZone`, `ABotanicusDeliveryDrone`.
- **Dépendances** Modèles de commandes, pigeon, panneau, plateforme, pots de vente, fonds et réputation.
- **Réseau / sauvegarde** Commandes, envois et plateforme répliqués. `CaptureSnapshot` et `RestoreSnapshot` couvrent aussi papiers et coursiers.

## Présentoirs et étagères

Présentoirs et étagères organisent les plantes à vendre et les objets à ranger.
- **Sources** `Sales/BotanicusSalesDisplayActor.cpp`, `Sales/BotanicusSalesShelfActor.cpp`, `Storage/BotanicusStorageShelfActor.cpp`, `BotanicusPlayerControllerSalesShelves.cpp`.
- **Symboles** `ABotanicusSalesDisplayActor::TryDepositQuickBarSalePot`, `TryMountSalePotState`, `TryReserveForVisitor`, `ABotanicusSalesShelfActor::CaptureSlots`, `RestoreSlots`, `ABotanicusStorageShelfActor::FindClosestAvailableStorageSlot`.
- **Dépendances** Pots de vente, inventaire, placement de meubles, visiteurs et plantes carnivores commerciales.
- **Réseau / sauvegarde** Slots de vente et présentoirs répliqués. Slots et pots de vente persistent dans les objets du monde.

## Visiteurs et clients

Le gestionnaire fait arriver les visiteurs et organise leur circuit d’achat et leurs files.
- **Sources** `Visitors/BotanicusVisitorManager.cpp`, `Visitors/BotanicusVisitorCharacter.cpp`, `Visitors/BotanicusVisitorZoneActor.h`.
- **Symboles** `ABotanicusVisitorManager::BuildVisitorCircuit`, `SpawnQueuedVisitor`, `RefreshCheckoutQueue`, `TryStartVisitorArrival`, `ABotanicusVisitorCharacter::AdmitFromQueue`, `CommitManualCheckout`.
- **Dépendances** Zones, rue et navettes, capacité, réputation, présentoirs et caisse.
- **Réseau / sauvegarde** Visiteurs et déplacement répliqués. Zones sauvegardées via `FBotanicusSavedVisitorZone`.

## Scanette, caisse et paiements

La caisse valide le scan du client, présente le paiement et crédite la vente à l’encaissement.
- **Sources** `Sales/BotanicusCashRegisterCheckout.cpp`, `Sales/BotanicusSelfCheckoutActor.cpp`, `Sales/Checkout/BotanicusCheckoutScanner.h`, `Sales/Checkout/BotanicusPaymentCoins.h`, `BotanicusPlayerControllerCheckout.cpp`.
- **Symboles** `ABotanicusCashRegisterActor::TryScanCustomer`, `CompleteCheckoutScan`, `TryCollectPayment`, `ABotanicusCheckoutScanner`, `ABotanicusPaymentCoins`, `ABotanicusPlayerController::ServerScanCheckoutCustomer`.
- **Dépendances** Visiteur et plante réservée, contrôleur, caisse automatique, fonds partagés, effets de caisse.
- **Réseau / sauvegarde** Transaction serveur, reçu et scan répliqués. `CaptureCheckout` et `RestoreCheckout` conservent les paiements en attente.

## Économie et réputation

L’état partagé centralise fonds, ventes, avis, tendances et réputation.
- **Sources** `BotanicusGameState.cpp`, `Economy/BotanicusRefundZoneActor.cpp`, `UI/BotanicusReputationWidget.cpp`.
- **Symboles** `ABotanicusGameState::GetSharedFunds`, `TrySpendSharedFunds`, `AddSharedFunds`, `RecordPlantSale`, `RecordVisitorSatisfaction`, `GetTrendAdjustedSalePrice`, `AdjustDeliveryOrderReputation`, `ABotanicusRefundZoneActor::TryRefundObject`.
- **Dépendances** Caisse, avis des visiteurs, catalogue, expéditions et zone de remboursement.
- **Réseau / sauvegarde** Fonds, compteurs et réputation répliqués et sauvegardés.

## Progression du magasin

Le niveau du magasin progresse par achat lorsque les objectifs de ventes, commandes et réputation sont atteints.
- **Sources** `BotanicusGameState.cpp`, `UI/BotanicusShopObjectivesWidget.cpp`, `UI/BotanicusDaySummaryWidget.cpp`.
- **Symboles** `ABotanicusGameState::AreMainShopUpgradeTasksComplete`, `GetMainShopUpgradeCost`, `TryUpgradeMainShop`, `GetMainShopVisitorCapacity`, `SetMainShopOpen`.
- **Dépendances** Fonds, compteurs de ventes et commandes, réputation, gestionnaire de visiteurs et HUD.
- **Réseau / sauvegarde** Niveau et ouverture du magasin répliqués et restaurés par le `GameMode`.

## Vendeurs et améliorations des équipements

Les vendeurs débloquent articles et capacités par paliers d’amélioration.
- **Sources** `Progression/BotanicusUpgradeVendor.cpp`, `Progression/BotanicusVendorProgression.h`, `BotanicusPlayerControllerVendor.cpp`, `Delivery/BotanicusDeliveryZoneProgression.cpp`.
- **Symboles** `ABotanicusUpgradeVendor::RequestUpgrade`, `FBotanicusVendorProgression::CanOrder`, `EBotanicusUpgradeTrack`, `ABotanicusGameState::BuyVendorUpgrade`, `RestoreVendorProgression`.
- **Dépendances** Fonds partagés, catalogue, interface du vendeur et livraison des équipements.
- **Réseau / sauvegarde** Achat serveur. `VendorProgression` est répliqué et sauvegardé.

## Cycle jour/nuit

L’horloge pilote les journées commerciales, le ciel et l’éclairage.
- **Sources** `BotanicusGameState.cpp`, `Environment/BotanicusAmbienceDirector.cpp`, `Environment/BotanicusDayNightMath.h`, `UI/BotanicusClockWidget.cpp`.
- **Symboles** `ABotanicusGameState::InitializeDayCycle`, `BeginShopDay`, `FinishShopDay`, `DidClockCrossMinute`, `BotanicusDayNight::Evaluate`, `ABotanicusAmbienceDirector::ApplyPresentation`.
- **Dépendances** Heure partagée, saison, indicateurs quotidiens, boutique clandestine et éclairage.
- **Réseau / sauvegarde** Heure et journée répliquées et restaurées via `DayTimeMinutes` et l’état de journée.

## Boutique clandestine

Le circuit clandestin gère les ventes de Noctiflores et la suspicion.
- **Sources** `IllegalTrade/BotanicusIllegalTradeManager.cpp`, `IllegalTrade/BotanicusIllegalPlanterActor.cpp`, `IllegalTrade/BotanicusIllegalCustomerCharacter.cpp`, `Environment/BotanicusClandestineDoor.cpp`.
- **Symboles** `ABotanicusGameState::RefreshIllegalTradeState`, `AddSuspicion`, `ABotanicusIllegalTradeManager::SpawnCustomer`, `ABotanicusIllegalCustomerCharacter::InitializeIllegalOrder`, `ABotanicusClandestineDoor::RefreshAuthority`, `ABotanicusIllegalPlanterActor::RestoreIllegalPlanterState`.
- **Dépendances** Horaire, routes de clients, jardinières clandestines, fonds, porte et ambiance dédiée.
- **Réseau / sauvegarde** Ventes et clients côté serveur. État de porte et clients répliqués, suspicion et jardinières sauvegardées.

## Saisons et météo

Le calendrier détermine la saison et le climat extérieur.
- **Sources** `Environment/BotanicusSeasonSettings.cpp`, `BotanicusGameState.cpp`, `Environment/BotanicusAmbienceDirector.cpp`, `UI/BotanicusOutdoorEnvironmentWidget.cpp`.
- **Symboles** `EBotanicusSeason`, `FBotanicusOutdoorEnvironmentState`, `UBotanicusSeasonSettings::EvaluateEnvironment`, `ABotanicusGameState::RefreshOutdoorEnvironment`.
- **Dépendances** Horloge, profils saisonniers de température et d’humidité, luminosité et présentation extérieure.
- **Réseau / sauvegarde** Extérieur répliqué et recalculé depuis le calendrier restauré.
- **Périmètre** Climat saisonnier implémenté. Précipitations et événements météo non confirmés dans le C++.

## Sauvegarde et chargement

Le mode de jeu restaure monde et joueurs depuis une sauvegarde versionnée.
- **Sources** `Save/BotanicusWorldSaveGame.h`, `BotanicusGameMode.cpp`, `Deliveroohrooh/BotanicusDeliveryOrderPersistence.cpp`.
- **Symboles** `UBotanicusWorldSaveGame`, `FBotanicusSavedWorldItem`, `FBotanicusSavedPlayerInventory`, `ABotanicusGameMode::LoadAutosave`, `RestoreWorldState`, `CapturePlayerInventory`, `RestorePlayerInventory`, `GetPlayerSaveKey`.
- **Dépendances** `UGameplayStatics::SaveGameToSlot`, `LoadGameFromSlot`, `GameState` et méthodes de capture/restauration propres aux acteurs.
- **Réseau / sauvegarde** Sauvegarde serveur, inventaires et commandes par clé joueur, reprise selon `SaveVersion`.

## Réplication multijoueur

Le sous-système en ligne gère les sessions et le serveur arbitre le monde partagé.
- **Sources** `Online/BotanicusMultiplayerSubsystem.cpp`, `BotanicusGameState.cpp`, `BotanicusPlayerController.h`. À la racine du projet, `Config/DefaultEngine.ini`.
- **Symboles** `UBotanicusMultiplayerSubsystem::HostSession`, `FindSessions`, `JoinSessionByIndex`, `LeaveSession`, `TravelToMap`, `GetLifetimeReplicatedProps` sur les classes concernées.
- **Dépendances** Sessions OnlineSubsystem, Steam, pilote IP de secours, `GameMode`, `GameState`, contrôleur et composants d’acteurs.
- **Réseau / sauvegarde** Listen server, RPC d’action, `OnRep` de présentation, hotbar `COND_OwnerOnly`, sauvegarde via `GameMode`.

## Interfaces utilisateur

Le contrôleur assemble HUD, interactions et panneaux de gestion ou d’inspection.
- **Sources** `BotanicusPlayerController.cpp`, `UI/BotanicusHudLayoutWidget.h`, `UI/BotanicusPlantContextSubsystem.cpp`, `UI/BotanicusOrderCatalogWidget.cpp`, `UI/BotanicusPlantInspectionWidget.cpp`.
- **Symboles** `ABotanicusPlayerController::InitializeHudLayoutWidget`, `InitializeInteractionTargetWidget`, `SetHudCursorMode`, `UBotanicusPlantContextSubsystem::ShowWidget`, `UBotanicusOrderCatalogWidget::RefreshCatalog`.
- **Dépendances** UMG, hotbar, cible d’interaction, `GameState`, catalogue, carnet et inspection des plantes.
- **Réseau** Widgets locaux, actions partagées via le contrôleur.

## Audio et effets Niagara

Les actions déclenchent des sons et effets de présentation.
- **Sources** `Audio/BotanicusAudioWorldSubsystem.cpp`, `Audio/BotanicusAudioRelay.cpp`, `Visuals/BotanicusJuiceWorldSubsystem.cpp`, `Visuals/BotanicusJuiceRelay.cpp`.
- **Symboles** `UBotanicusAudioWorldSubsystem::Emit`, `PlayPrivate`, `ABotanicusAudioRelay::MulticastFeedback`, `UBotanicusJuiceWorldSubsystem::SpawnBurst`, `ABotanicusJuiceRelay::MulticastPlant`.
- **Dépendances** Catalogue audio et réglages d’effets, Niagara, actions d’arrosage, de culture, de placement et de caisse.
- **Réseau** Relais et multicasts d’événements, lecture et effets sur les clients concernés.

## Animations et emotes

L’animation du robot couvre déplacements, portage, interactions et emotes.
- **Sources** `BotanicusRobotAnimInstance.cpp`, `BotanicusRobotAnimInstanceEmotes.cpp`, `BotanicusCharacterEmotes.cpp`, `BotanicusPlayerControllerEmotes.cpp`, `Presentation/BotanicusEmoteMotion.cpp`.
- **Symboles** `UBotanicusRobotAnimInstance::NativeUpdateAnimation`, `UpdateBoxCarryState`, `UpdateRobotEmoteMontage`, `ABotanicusCharacter::RequestRobotEmote`, `ServerPlayRobotEmote`, `FBotanicusEmoteMotionSource::PrepareRootMotion`.
- **Dépendances** `UBotanicusEmoteCatalog`, montages et root motion, présentation de l’objet tenu, `UBotanicusRadialEmoteMenu` et caméra d’emote.
- **Réseau** RPC serveur de lancement et d’annulation. Menu et caméra locaux.

## Caméra et post-traitement

La caméra combine effets de gameplay, surbrillance et profondeur de champ des emotes. En première personne, la vue locale est ancrée à la capsule pour filtrer les mouvements de la tête animée. L’accroupissement garde une transition de hauteur.
- **Sources** `BotanicusCameraManager.cpp`, `BotanicusCameraManagerEffects.cpp`, `BotanicusCharacterEmoteCamera.cpp`, `Visuals/BotanicusCartoonWorldSubsystem.cpp`.
- **Symboles** `ABotanicusCameraManager::UpdateCamera`, `ApplyGameplayPostProcessEffects`, `PlayGameplayPostProcessEffect`, `ABotanicusCharacter::BuildEmoteDepthOfField`, `UBotanicusCartoonWorldSubsystem::ApplyToCamera`.
- **Dépendances** Personnage, contrôleur, `UBotanicusLocalPlayer`, profil post-traitement et composant de surbrillance.
- **Réseau** L’emote locale suspend l’envoi des mises à jour client de la caméra.

## Robot jardinier et outil multifonction

Le jardinier arrose les pots réservés et l’outil multifonction adapte son action à la cible.
- **Sources** `Gardening/BotanicusGardeningRobot.cpp`, `Gardening/BotanicusGardeningSubsystem.h`, `Gardening/BotanicusGardeningRobotBase.h`, `Tools/BotanicusMultiToolComponent.h`.
- **Symboles** `UBotanicusGardeningSubsystem::Reserve`, `ABotanicusGardeningRobot::ReturnToBase`, `ApplyElectricWhip`, `UBotanicusMultiToolComponent::ResolveAim`, `TryWhip`, `ABotanicusGardeningRobotBase::CaptureRobot`.
- **Dépendances** Navigation, interface d’arrosage automatique des pots, eau et batterie, outil de la hotbar, déblocage `ABotanicusGameState::UnlockElectricWhip`.
- **Réseau / sauvegarde** Robot, batterie et eau répliqués. Persistance via `FBotanicusGardeningSave`.

## Préparation et terminal de commande

Un établi améliorable sert de surface de travail et donne accès au terminal de commande.
- **Sources** `Preparation/BotanicusWorkSurfaceActor.cpp`, `Preparation/BotanicusPreparationWorkbenchActor.cpp`, `Preparation/BotanicusComputerActor.cpp`.
- **Symboles** `ABotanicusWorkSurfaceActor::IsCatalogItemCompatible`, `ABotanicusPreparationWorkbenchActor::UpgradeWorkbench`, `RestoreWorkbenchLevel`, `ABotanicusPlayerController::ServerUseComputer`, `OpenOrderCatalogFromComputer`.
- **Dépendances** Placement de meubles et de pots de vente, catalogue d’objets, coûts et interface de commande.
- **Réseau / sauvegarde** Terminal via RPC serveur. Niveau d’établi répliqué et sauvegardé.

## Bâtiments, chemins et zones

Les bâtiments et chemins structurent les zones de circulation et d’activité.
- **Sources** `Building/BotanicusCatalogBuildingActor.cpp`, `Building/BotanicusCommunicationDoorActor.cpp`, `Path/BotanicusPathActor.cpp`, `Path/BotanicusRoadNetwork.h`.
- **Symboles** `ABotanicusCatalogBuildingActor::AddBuildingPart`, `ABotanicusCommunicationDoorActor`, `ABotanicusPathActor::RebuildPathMeshes`, `FBotanicusRoadNetwork`, `ABotanicusRefundZoneActor::TryRefundObject`.
- **Dépendances** Catalogue de construction, placement, circuits de visiteurs et fonds partagés.
- **Réseau / sauvegarde** Bâtiments, portes et chemins répliqués. Zones, points de chemins et bâtiments sauvegardés.

## Carnet, ping et lampe frontale

Le carnet expose les découvertes, le ping marque une position et la lampe éclaire la vue.
- **Sources** `Delivery/BotanicusBotanistBookActor.cpp`, `UI/BotanicusBotanistNotebookWidget.cpp`, `Ping/BotanicusPingMarker.cpp`, `BotanicusCharacterFlashlight.cpp`.
- **Symboles** `ABotanicusBotanistBookActor`, `ABotanicusPlayerController::ServerUseBotanistBook`, `ServerPlacePing`, `ABotanicusPingMarker::InitializePing`, `ABotanicusCharacter::ToggleHeadFlashlight`, `ServerSetManualFlashlightOverride`.
- **Dépendances** Découvertes du `GameState`, inventaire et interactables, contrôleur et échantillonnage lumineux.
- **Réseau / sauvegarde** Présentation du carnet et ping répliqués. Découvertes sauvegardées dans le monde.
