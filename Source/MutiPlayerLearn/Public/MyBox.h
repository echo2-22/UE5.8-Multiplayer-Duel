// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MyBox.generated.h"

class UTextRenderComponent;
class UStaticMeshComponent;
class USceneComponent;

UCLASS()
class MUTIPLAYERLEARN_API AMyBox : public AActor
{
	GENERATED_BODY()
	
public:	
	// Sets default values for this actor's properties
	AMyBox();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	
	UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="MyComponent")
	TObjectPtr<UStaticMeshComponent> BaseMesh;
	UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="MyComponent")
	TObjectPtr<USceneComponent> Root;
	UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="MyComponent")
	TObjectPtr<UTextRenderComponent> TextRender;
	
	UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="MyComponent")
	TObjectPtr<UTextRenderComponent> ValueTextRender;
	UPROPERTY(ReplicatedUsing=OnRep_RepValue,BlueprintReadWrite,Category="MyVar")
	int32 RepValue;
	
	
	UFUNCTION()
	void CheckAuthority();

	FTimerHandle TestTimer;
	UFUNCTION(BlueprintCallable,Category="RepFunction")
	void DecreaseReplicated();
	
public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	void GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const override;
	UFUNCTION(BlueprintCallable,Category="MyFunction")
	void UpdateRepValue(int32 NewValue);
	
	UFUNCTION(BlueprintCallable,Category="OnRepFunction")
	void OnRep_RepValue();
	
};
