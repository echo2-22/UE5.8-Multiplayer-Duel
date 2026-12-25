// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "StartMenuWidget.generated.h"

class UMutiplayerSubsystem;

/**
 * 
 */
UCLASS()
class MUTIPLAYERLEARN_API UStartMenuWidget : public UUserWidget
{
	GENERATED_BODY()
protected:
	
	virtual bool Initialize() override;
	
	 UPROPERTY(BlueprintReadOnly,Category="Subsystem")
	TObjectPtr<UMutiplayerSubsystem> Subsystem;
	
	UFUNCTION(BlueprintCallable,Category="BtnClick")
	void OnCreateServerBtnClick(FString ServerName,FString ServerPath);
	UFUNCTION(BlueprintCallable,Category="BtnClick")
	void OnJoinGameBtnClick(FString ServerName);
	
	
};
