// BWF MetaEdit Riff - RIFF stuff for BWF MetaEdit
//
// This code was created in 2010 for the Library of Congress and the
// other federal government agencies participating in the Federal Agencies
// Digital Guidelines Initiative and it is in the public domain.
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
#ifndef Riff_C2PA_HelpersH
#define Riff_C2PA_HelpersH
#if defined(ENABLE_C2PA)
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#include "Riff/Riff_Base.h"
#include "Riff/Riff_Handler.h"

//---------------------------------------------------------------------------
#include <string>
#include <utility>
#include <vector>
struct C2paBuilder;
struct C2paContext;
struct C2paSigner;

//---------------------------------------------------------------------------
bool C2PA_Load();
void C2PA_Unload();
bool C2PA_Available();
void C2PA_Validate(Riff_Handler* Handler, Riff_Base::global* Global);

//---------------------------------------------------------------------------
//History of a file from its manifests (crJSON content), one item per action, the oldest first
//The values of an item are in the same order as the names. If there is no manifest, there is only one item with the status
std::vector<std::string> C2PA_History_Names();
std::vector<std::vector<std::string> > C2PA_History(const std::string& Manifests, const std::string& Status);

//---------------------------------------------------------------------------
//What is done on the file at the same time as the signature, for the history in the signed manifest
struct c2pa_operations
{
    bool                                                IsModified;
    std::vector<std::string>                            Fields;                 //Names of the modified fields
    std::vector<std::string>                            Chunks_Removed;         //Names of the removed chunks
    std::string                                         AudioMD5;               //MD5 of the audio data, empty if not computed
    bool                                                AudioMD5_IsStored;      //There was a stored MD5 before the modification...
    bool                                                AudioMD5_IsVerified;    //... and it is same as the computed one
    std::vector<std::pair<std::string, std::string> >   Metadata;               //JSON-LD name (with prefix) and value, added to the signed manifest

    c2pa_operations() : IsModified(false), AudioMD5_IsStored(false), AudioMD5_IsVerified(false) {}
};

//---------------------------------------------------------------------------
//Signing is in 2 steps:
//- Prepare(), before the file is modified: checks everything which can be checked, and reads the existing manifest
//  while it still matches the content of the file
//- Sign(), once the modified file is written (or without writing it, with an external manifest)
class C2PA_Signing
{
public:
    C2PA_Signing();
    ~C2PA_Signing();

    //Parent: file declared by the user as the one from which the signed file is made, NULL if there is none
    bool Prepare(Riff_Handler* Handler, Riff_Base::global* Global, Riff_Base::global* Parent, const c2pa_operations& Operations);
    bool Sign(Riff_Handler* Handler, Riff_Base::global* Global);

private:
    C2PA_Signing(const C2PA_Signing&);
    C2PA_Signing& operator=(const C2PA_Signing&);

    bool Sign_Sidecar(Riff_Handler* Handler, Riff_Base::global* Global);
    std::string Failure_Get(bool IsWritten, const std::string& Error) const; //IsWritten: the modified file is already written

    bool            IsModified; //There are other modifications of the file
    bool            KeepHistory; //The existing manifest (of the parent file if there is one) is kept as history
    C2paContext*    Context;
    C2paSigner*     Signer; //NULL with an external manifest, the signer belongs to the context
    C2paBuilder*    Builder;
};

//---------------------------------------------------------------------------
//Issues the user should know after a signature, the signed file must be loaded
void C2PA_SignedWarnings(Riff_Handler* Handler, Riff_Base::global* Global);

//---------------------------------------------------------------------------
#endif // defined(ENABLE_C2PA)
#endif // Riff_C2PA_HelpersH