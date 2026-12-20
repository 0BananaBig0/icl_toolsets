" Copyright 2026 The ICL Toolsets Authors. SPDX-License-Identifier: MIT
" IEEE 1687-2014 clause 6: ICL is a separate language from PDL/Tcl.
if exists('b:current_syntax')
  finish
endif
let s:save_cpo = &cpo
set cpo&vim
syntax case match

" Keep the expected name across intervening comments, including keyword names.
let s:block = '/\*\%(\_[^*]\|\*\+\_[^*/]\)*\*\+/'
for s:target in ['iclName', 'iclTypeName', 'iclLinkName', 'iclLinkOf', 'iclProtocol',
      \ 'iclInstanceName', 'iclTypeReference', 'iclScope']
  let s:groups = s:target ==# 'iclProtocol' ? 'iclConstant,iclTypeName' : s:target
  execute 'syntax cluster ' . s:target . ' contains=' . s:groups . ',' . s:target . 'Comment'
  execute 'syntax match ' . s:target . 'Comment contained transparent #//.*\|' . s:block
        \ . '# contains=iclLineComment,iclBlockComment nextgroup=@' . s:target . ' skipwhite skipnl skipempty'
endfor
unlet s:target s:groups

syntax keyword iclTypeKeyword Module Enum nextgroup=@iclTypeName skipwhite skipnl skipempty
syntax keyword iclTypeReference Of RefEnum nextgroup=@iclTypeName skipwhite skipnl skipempty
syntax match iclTypeName contained /\<[A-Za-z][A-Za-z0-9_]*\>/ nextgroup=@iclScope skipwhite skipnl skipempty
syntax match iclTypeName contained /::/ nextgroup=@iclTypeName skipwhite skipnl skipempty
syntax match iclScope contained transparent /::/ contains=iclTypeName nextgroup=@iclTypeName skipwhite skipnl skipempty
" AccessLink selects a protocol, while Instance can name a module called Generic.
syntax keyword iclDeclaration AccessLink nextgroup=@iclLinkName skipwhite skipnl skipempty
syntax match iclLinkName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclName nextgroup=@iclLinkOf skipwhite skipnl skipempty
if get(g:, 'icl_pdl_modern_syntax_groups', 0)
  syntax keyword iclLinkOf contained Of nextgroup=@iclProtocol skipwhite skipnl skipempty
else
  " Keep the original synID() name while selecting the AccessLink protocol.
  syntax match iclLinkOf contained transparent /\<Of\>/ contains=iclTypeReference
        \ nextgroup=@iclProtocol skipwhite skipnl skipempty
endif
" Origen's lowercase of applies only after an instance name.
syntax keyword iclDeclaration Instance nextgroup=@iclInstanceName skipwhite skipnl skipempty
syntax match iclInstanceName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclName nextgroup=@iclTypeReference skipwhite skipnl skipempty
syntax keyword iclTypeReference contained of nextgroup=@iclTypeName skipwhite skipnl skipempty
syntax keyword iclName of
syntax keyword iclDeclaration Parameter LocalParameter Attribute Alias
      \ ScanRegister DataRegister LogicSignal ScanMux DataMux ClockMux
      \ OneHotScanGroup OneHotDataGroup ScanInterface PortGroup
      \ NameSpace UseNameSpace nextgroup=@iclName skipwhite skipnl skipempty
syntax keyword iclPort ScanInPort ScanOutPort ShiftEnPort CaptureEnPort UpdateEnPort
      \ SelectPort ResetPort TCKPort ClockPort ToClockPort TMSPort TRSTPort
      \ ToTCKPort ToTMSPort ToTRSTPort ToShiftEnPort ToCaptureEnPort ToUpdateEnPort
      \ ToResetPort ToSelectPort ToIRSelectPort AddressPort WriteEnPort ReadEnPort
      \ DataInPort DataOutPort nextgroup=@iclName skipwhite skipnl skipempty
syntax match iclName contained /\<[A-Za-z][A-Za-z0-9_]*\>/
syntax keyword iclProperty AllowBroadcastOnScanInterface AccessTogether
      \ ActivePolarity ActiveSignals AddressValue BSDLEntity Chain
      \ DefaultLoadValue DifferentialInvOf Enable FreqDivider FreqMultiplier Period
      \ InputPort Port ReadCallBack ResetValue
      \ WriteCallBack iApplyEndState LaunchEdge SelectedBy
syntax keyword iclProperty Source CaptureSource ScanInSource ReadDataSource
      \ WriteDataSource WriteEnSource nextgroup=@iclName skipwhite skipnl skipempty
syntax keyword iclConstant STD_1149_1_2001 STD_1149_1_2013 Generic High Low Rising Falling
syntax match iclInclude /#include\>/
syntax match iclParameter /\$[A-Za-z][A-Za-z0-9_]*/
" Origen compatibility. Later IEEE number matches win at the same apostrophe.
syntax match iclString /\w\@<!'\%([^'\\]\|\\.\)*'\w\@!/
syntax match iclNumber /\<[0-9][0-9_]*\>/
" Mirror lexer NUMGAP; keep comments inside a literal in their comment groups.
let s:gap = '\%(\_s\|//.*\n\|' . s:block . '\)*'
execute 'syntax match iclNumber #\<[0-9][0-9_]*' . s:gap . '[afpnum]\=s\># contains=iclBlockComment,iclLineComment'
let s:based = '\%(\%(\<[0-9][0-9_]*\|\$[A-Za-z][A-Za-z0-9_]*\)' . s:gap . '\)\='
execute "syntax match iclNumber #" . s:based . "'[bB]" . s:gap . '[01xX][01xX_]*\># contains=iclBlockComment,iclLineComment'
execute "syntax match iclNumber #" . s:based . "'[hH]" . s:gap . '[0-9a-fA-FxX][0-9a-fA-FxX_]*\># contains=iclBlockComment,iclLineComment'
execute "syntax match iclNumber #" . s:based . "'[dD]" . s:gap . '[0-9][0-9_]*\># contains=iclBlockComment,iclLineComment'
unlet s:block s:gap s:based
syntax match iclOperator /[~!&|^=+*%\/<>-]/
" Tessent LogicSignal expressions. Skip namespace and range colons.
syntax region iclConditional transparent matchgroup=iclOperator start=/?/
      \ skip=/::/ end=/:/ end=/\ze[;}]/ contains=TOP
syntax region iclConditionalRange contained containedin=iclConditional transparent start=/\[/ end=/\]/ end=/\ze[;}]/ contains=TOP
syntax match iclConstant /<[DR]>/
syntax region iclString start=/"/ skip=/\\\\\|\\"/ end=/"/
syntax keyword iclTodo TODO FIXME XXX NOTE contained
syntax region iclBlockComment start=/\/\*/ end=/\*\// contains=iclTodo,@Spell
syntax match iclLineComment /\/\/.*/ contains=iclTodo,@Spell
" Reconstruct nextgroup across nearby line breaks when redrawing mid-buffer.
syntax sync ccomment iclBlockComment minlines=10

highlight default link iclTypeKeyword Structure
highlight default link iclTypeReference Keyword
highlight default link iclTypeName Type
highlight default link iclDeclaration Keyword
highlight default link iclPort Type
highlight default link iclName Identifier
highlight default link iclLinkOf iclTypeReference
highlight default link iclProperty Keyword
highlight default link iclConstant Constant
highlight default link iclInclude Include
highlight default link iclParameter Identifier
highlight default link iclNumber Number
highlight default link iclOperator Operator
highlight default link iclString String
highlight default link iclTodo Todo
highlight default link iclBlockComment Comment
highlight default link iclLineComment Comment
let b:current_syntax = 'icl'
let &cpo = s:save_cpo
unlet s:save_cpo
