// Fill out your copyright notice in the Description page of Project Settings.


#include "MyBox.h"

#include "Components/TextRenderComponent.h"
#include "Net/UnrealNetwork.h"

// Sets default values
AMyBox::AMyBox()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
	
	Root=CreateDefaultSubobject<USceneComponent>("Root");
	SetRootComponent(Root);
	BaseMesh=CreateDefaultSubobject<UStaticMeshComponent>("BaseMesh");
	BaseMesh->SetupAttachment(Root);
	
	TextRender=CreateDefaultSubobject<UTextRenderComponent>("TextRender");
	TextRender->SetupAttachment(Root);
	
	ValueTextRender=CreateDefaultSubobject<UTextRenderComponent>("ValueText");
	ValueTextRender->SetupAttachment(Root);
	RepValue =50;
}

// Called when the game starts or when spawned
void AMyBox::BeginPlay()
{
	Super::BeginPlay();
	CheckAuthority();
	SetReplicates(true);
	SetReplicateMovement(true);
	
	GetWorld()->GetTimerManager().SetTimer(TestTimer,this,&AMyBox::DecreaseReplicated,2.0f,false);
	
}

void AMyBox::CheckAuthority()
{
	
	if(GetLocalRole() == ROLE_Authority)
	{
		TextRender->SetText(FText::FromString("Authority"));
	}
	else
	{
		TextRender->SetText(FText::FromString("No Authority"));
	} 
		
}

void AMyBox::DecreaseReplicated()
{
	if (HasAuthority())
	{
		RepValue--;
		FString ValueStr=FString::Printf(TEXT("RepValue:%d"),RepValue);
		ValueTextRender->SetText(FText::FromString(ValueStr));
		if (RepValue>0)
		{
			GetWorld()->GetTimerManager().SetTimer(TestTimer,this,&AMyBox::DecreaseReplicated,2.0f,false);

		}
	}
}

// Called every frame
void AMyBox::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	

}

void AMyBox::GetLifetimeReplicatedProps(TArray<class FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMyBox,RepValue)
}

void AMyBox::UpdateRepValue(int32 NewValue)
{
	RepValue = NewValue;
}

void AMyBox::OnRep_RepValue()
{
	FString ValueStr=FString::Printf(TEXT("RepValue:%d"),RepValue);
	ValueTextRender->SetText(FText::FromString(ValueStr));
}

