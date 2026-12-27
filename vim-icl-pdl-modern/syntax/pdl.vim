" Copyright 2026 The ICL Toolsets Authors. SPDX-License-Identifier: MIT
" IEEE 1687-2014 clauses 7-8: extend the editor's Tcl runtime, never ICL syntax.
if exists('b:current_syntax')
  finish
endif
runtime! syntax/tcl.vim
unlet! b:current_syntax
let s:save_cpo = &cpo
set cpo&vim
syntax case match
syntax iskeyword @,48-57,_,192-255

" IEEE 7.7 permits CRLF. A Unix buffer can retain the CR in mixed files.
syntax match tclLineContinue /\\\r$/
let s:ws = '\%(\s\|\\\r\=\n\)'
let s:gap = s:ws . '\+'
" Bracketed script boundaries and grouped vectors also allow plain newlines.
let s:lineBreak = '\\\=\r\=\n'
let s:listSpace = '\%(\s\|' . s:lineBreak . '\)'
let s:space = s:listSpace . '*'
" A command substitution can end before a suffix, as in [iGetReadData r -hex]x.
let s:wordEnd = '\ze}*\%([];[:space:]]\|\\\=\r\=$\)'
" Only an unpaired final backslash continues a Tcl command or comment.
" Check for end of line first. A scan vector can be thousands of bits long.
let s:unpaired = '\\\@1<!\%(\\\\\)*\\\r\='
let s:commandEnd = ' end=/\ze[]};]\|\%($\)\%(' . s:unpaired . '\)\@<!/'
" The Tcl runtime omits substitutions in quotes starting in column one.
" A backslash continuation can put a PDL argument there.
syntax region tclString start=/^"/ skip=/\\\\\|\\"/ end=/"/
      \ contains=@tclSpecialC,@tclVarRefC,tclEmbeddedStatement,@Spell
" Braced data can look like a script, including a leading comment.
syntax keyword tclCommand puts nextgroup=pdlMessage,pdlLiteralContinue
" Keep option-like list elements such as -si out of the PDL switch rules.
syntax keyword tclCommand list nextgroup=@pdlListArgs skipwhite
syntax cluster pdlListArgs contains=pdlListItem,pdlListContinue
syntax match pdlLiteralContinue contained transparent /\%(\s*\\\r\=\n\)\+/
      \ contains=tclLineContinue nextgroup=pdlMessage
syntax keyword tclCommand set nextgroup=pdlSetVariable
execute 'syntax match pdlSetVariable contained transparent /\%#=2' . s:gap
      \ . '\%(::\)\=\h\w*\%(::\h\w*\)*\%((\$\=\w\+)\)\=/'
      \ . ' contains=tclVarRef,tclLineContinue nextgroup=pdlMessage,pdlLiteralContinue,pdlVectorGap'
" Tessent caches vectors with set or dict set. Skip only bare dictionary
" keys such as $regi or ${controller_instance}.DATA before the radix.
execute 'syntax match pdlVectorGap contained transparent /\%#=2' . s:gap
      \ . '\%(\%(\${\h\w*}\|[.$:[:alnum:]_]\)\+' . s:gap . '\)*\ze0[bBxX][$[]/'
      \ . ' contains=tclVarRef,tclLineContinue nextgroup=pdlNumber'

syntax keyword pdlCommand iReset iApply iRunLoop iMerge iGetStatus containedin=tclEmbeddedStatement
" TestMAX PDL-1008 shows -level here. Tcl return also takes -level.
syntax keyword pdlCommand iPDLLevel containedin=tclEmbeddedStatement nextgroup=@pdlLevelArg skipwhite
syntax cluster pdlLevelArg contains=pdlLevelOption,pdlLevelContinue
" Tcl braces make the message literal. Quoted messages still use Tcl syntax.
syntax keyword pdlCommand iNote containedin=tclEmbeddedStatement nextgroup=@pdlNote
syntax keyword pdlCommand iSetFail containedin=tclEmbeddedStatement nextgroup=@pdlText
syntax cluster pdlNote contains=pdlMessage,pdlNoteContinue,pdlMessageTag,pdlNoteGap
syntax cluster pdlText contains=pdlMessage,pdlTextContinue,pdlTextGap
" Only the first iNote word can be a tag. Leave the space for Tcl quotes.
" A continuation can place the next word in column one.
let s:tag = '\%(comment\|status\)'
for [s:target, s:guard] in [['pdlNote', '\%(-' . s:tag . '[]{}]\)\@!'], ['pdlText', '']]
  execute 'syntax match ' . s:target . 'Gap contained transparent /\s*\ze' . s:guard
        \ . '[^]};{"[:space:]]/ contains=NONE nextgroup=pdlBareMessage'
  execute 'syntax match ' . s:target . 'Continue contained transparent /\s*\\\r\=$/'
        \ . ' contains=tclLineContinue nextgroup=@' . s:target . ' skipnl'
endfor
unlet s:target s:guard
let s:variable = '\$\%({[^}]*}\|\%(::\)\=\h\w*\%(::\h\w*\)*\%(([$:A-Za-z0-9_{},.]\+)\)\=\)'
let s:argumentEnd = '\ze\%([]};[:space:]]\|\\\=\r\=$\)'
execute 'syntax region pdlBareMessage contained start=/\S/ skip=/\\[^\r]/'
      \ . ' end=/' . s:argumentEnd . '/ contains=pdlMessageEscape,tclVarRef,tclEmbeddedStatement'
" A message tag introduces a separate argument. Punctuation inside a
" bare word such as -status{foo}bar must not start a braced message.
let s:tag .= '\ze[]}]*\%([;[:space:]]\|\\\=\r\=$\)'
execute 'syntax match pdlMessageTag contained transparent /\%#=1\s*-' . s:tag
      \ . '/ contains=pdlOption nextgroup=@pdlText'
syntax region pdlMessage contained matchgroup=pdlMessage start=/\s*{/ end=/}/
      \ contains=pdlMessage,pdlMessageEscape
" Leave a retained CR after the backslash to tclLineContinue in defaults.
syntax match pdlMessageEscape contained transparent /\\[^\r]/ contains=NONE
      \ containedin=pdlCatchBody,pdlCommentBody,pdlScriptBrace
" IEEE 7.6(k): a command spelling in a static target or enum position is a name.
syntax keyword pdlCommand iProcsForModule iRead iWrite
      \ iOverrideScanInterface iClock iClockOverride iTake iRelease iState
      \ iGetReadData iGetMiscompares containedin=tclEmbeddedStatement
      \ nextgroup=@pdlOperand skipwhite
" IEEE 7.9.6–7.9.7 reserve a lone dash for resetting the first argument.
syntax keyword pdlCommand iUseProcNameSpace iPrefix containedin=tclEmbeddedStatement
      \ nextgroup=@pdlPrefixArg skipwhite
syntax cluster pdlPrefixArg contains=@pdlOperand,pdlPrefixReset,pdlPrefixContinue
" Check the command boundary only after matching a known helper. Its
" opening bracket may already belong to a Tcl substitution.
syntax cluster pdlScopeArg contains=pdlOption,pdlScopeContinue
let s:queries = 'display_message add_config_message get_config_elements get_config_value'
      \ . ' get_current_design get_icl_instances get_icl_modules get_iclock_option'
      \ . ' get_logic_bist_pattern_data get_name_list get_pattern_set_option get_single_attribute_value'
      \ . ' get_single_name sizeof_collection get_instrument_parent_icl_module_list'
let s:queries = '\%(' . join(split(s:queries), '\|') . '\)'
for [s:pattern, s:args] in [[s:queries, 'pdlShellArgs'], ['get_icl_scope', '@pdlScopeArg skipwhite'],
      \ ['catch_output', 'pdlCatchScript'], ['foreach_in_collection', 'pdlTwoArgs']]
  execute 'syntax match tclCommand excludenl /\%#=1\<' . s:pattern
        \ . '\%(\%(^\|[[;{]\)\s*\%(::\)\=\w\+\)\@<=' . s:wordEnd
        \ . '/ containedin=tclEmbeddedStatement nextgroup=' . s:args
endfor
unlet s:queries s:pattern s:args
" catch_output evaluates its first argument before processing the switches.
execute 'syntax match pdlCatchScript contained transparent /\%#=2' . s:gap . '\ze{/'
      \ . ' contains=tclLineContinue nextgroup=pdlCatchBody'
syntax region pdlCatchBody contained transparent matchgroup=pdlFormalBrace
      \ start=/{/ end=/}/ contains=TOP nextgroup=pdlShellArgs
syntax region pdlScriptBrace contained transparent containedin=pdlCatchBody,pdlCommentBody,pdlScriptBrace
      \ matchgroup=pdlFormalBrace start=/{/ end=/}/ contains=TOP
execute 'syntax match pdlCatchScript contained transparent /\%#=2' . s:gap . '\%(::\)\=\h\w*\%(::\h\w*\)*/'
      \ . ' contains=TOP nextgroup=pdlShellArgs'
execute 'syntax match pdlCatchScript contained transparent /\%#=2' . s:gap
      \ . '\%(' . s:variable . '\|["[]\)/'
      \ . ' contains=tclVarRef,tclString,tclEmbeddedStatement,tclLineContinue nextgroup=pdlShellArgs'
execute 'syntax region pdlShellArgs contained transparent start=/\s\|\\\r\=$/' . s:commandEnd
      \ . ' contains=pdlShellOption,pdlShellLiteral,pdlMessageEscape,tclNumber,tclBoolean,'
      \ . 'tclVarRef,tclLineContinue,tclEmbeddedStatement'
" Braces and quotes group Tcl data only at the start of a word.
syntax match pdlShellLiteral contained transparent /\S\@1<!{/ contains=pdlMessage
syntax match pdlShellLiteral contained transparent /\s"\|^"/ contains=tclString
syntax keyword pdlCommand iPulseClock iEvent
      \ containedin=tclEmbeddedStatement nextgroup=@pdlOperand skipwhite
syntax keyword pdlCommand iForcePort iComparePort containedin=tclEmbeddedStatement
      \ nextgroup=@pdlPortArg skipwhite
syntax cluster pdlPortArg contains=pdlPortTarget,pdlPortContinue
syntax cluster pdlPortData contains=@pdlOperand,pdlPortValue,pdlPortDataContinue
syntax keyword pdlCommand iSuspendPdlRetargeting iResumePdlRetargeting
      \ containedin=tclEmbeddedStatement
syntax cluster pdlTapState contains=pdlConstant,tclString,pdlTapContinue
syntax keyword pdlCommand iGoToTapState containedin=tclEmbeddedStatement nextgroup=@pdlTapState skipwhite
syntax keyword pdlConstant contained IDLE IRPAUSE DRPAUSE
syntax keyword pdlCommand iProc iTopProc containedin=tclEmbeddedStatement nextgroup=pdlDefinition
syntax keyword pdlCommand iCall containedin=tclEmbeddedStatement nextgroup=@pdlProc skipwhite
" Give tclString a chance to match before skipwhite consumes the space
" that Tcl's opening-quote pattern needs. Keep spaces out of name groups.
syntax cluster pdlProc contains=pdlProcedure,pdlProcContinue,pdlGrouped,pdlValue,pdlProcPrefix
" IEEE 7.9.5 uses pairs for defaults. Level 1 can also brace the value.
" Look for the body opener so an omitted argument list in Origen examples
" leaves commands visible.
execute 'syntax match pdlFormals contained transparent /\%#=2' . s:gap . '\ze{/'
      \ . ' contains=tclLineContinue nextgroup=pdlFormalList'
" Match simple pairs directly, including escaped braces and Tcl variable
" references inside quotes. Deeper lists use the recursive pdlMessage.
let s:item = '\_[^{}\\]\|\\\_.'
let s:flat = '{\%(' . s:item . '\|{\%(' . s:item . '\)*}\)*}'
let s:body = '}' . s:ws . '*{'
let s:pairStart = '{' . s:space . '\a\w*' . s:listSpace
" A leading name-value pair identifies a list before inspecting its contents.
let s:firstPair = s:space . s:pairStart
" To distinguish an omitted list from a braced call argument, check for
" the body or another pair across the line break. An open value continues
" unless the line ends a call. pdlMessage balances the actual nested data.
let s:tail = '.*\%(\n[^{;#]*\)\=}' . s:space . '}' . s:space
      \ . '\%(' . s:flat . s:space . '\)*' . s:body
let s:nextPair = '.*}\s*}\s*\r\=\n' . s:space . '{'
let s:nested = s:pairStart . s:space . '{'
      \ . '\%(' . s:tail . '\|' . s:nextPair . '\|\%(.*}\s*}\)\@!\)'
execute 'syntax region pdlFormalList contained transparent matchgroup=pdlFormalBrace'
      \ . ' start=/\%#=2{\ze\%(' . s:firstPair . '\|\%(\_[^{};#"]\|' . s:flat . '\)*'
      \ . '\%(' . s:body . '\|' . s:nested . '\)\)/ end=/}/'
      \ . ' contains=pdlFormal,pdlDefault,tclLineContinue nextgroup=pdlBodyOpen'
unlet s:item s:flat s:body s:nested s:pairStart s:firstPair s:nextPair s:tail
syntax region pdlDefault contained transparent matchgroup=pdlFormalBrace start=/{/ end=/}/
      \ contains=pdlFormal,pdlDefaultNumber,tclVarRef,pdlQuotedDefault,tclLineContinue,pdlMessage,pdlMessageEscape
" Grouped digits in defaults are Tcl strings. Only bare digits start numbers.
syntax match pdlDefaultNumber contained transparent /\<\d/ contains=pdlNumber,tclNumber
" A quote starts a list element only at a word boundary. The enclosing
" braced argument list makes brackets and dollar signs literal here.
syntax region pdlQuotedDefault contained matchgroup=tclString start=/\%(^\|\s\)\zs"/
      \ skip=/\\\\\|\\"/ end=/"/
" Level 1 can supply a Tcl word instead of a literal formal list.
execute 'syntax match pdlFormals contained transparent /\%#=2' . s:gap . '[$"[]/'
      \ . ' contains=tclVarRef,tclString,tclEmbeddedStatement,tclLineContinue nextgroup=pdlBodyOpen'
" A nested pair here is a default argument, not a braced call value.
syntax match pdlFormal contained transparent /\<[A-Za-z][A-Za-z0-9_.:]*/ contains=pdlName
" Balance a comment-led script even when nested inside catch_output.
execute 'syntax match pdlBodyOpen contained transparent /\%#=2' . s:ws . '*\ze{' . s:ws . '*#/'
      \ . ' contains=tclLineContinue nextgroup=pdlCommentBody'
syntax region pdlCommentBody contained transparent matchgroup=pdlFormalBrace
      \ start=/{/ end=/}/ contains=TOP
" A Tcl script starts a fresh command, unlike a braced data argument.
" Match forward from the keyword once, even for long conditions.
syntax keyword tclConditional try catch else finally containedin=tclEmbeddedStatement nextgroup=pdlBodyOpen
syntax keyword tclConditional if elseif containedin=tclEmbeddedStatement nextgroup=pdlCondition
syntax keyword tclRepeat while containedin=tclEmbeddedStatement nextgroup=pdlCondition
syntax keyword tclRepeat foreach containedin=tclEmbeddedStatement nextgroup=pdlTwoArgs
" for takes scripts in positions one, three and four.
syntax keyword tclRepeat for containedin=tclEmbeddedStatement nextgroup=pdlBodyOpen,pdlTwoArgs,pdlForArgs
syntax keyword tclProcCommand proc containedin=tclEmbeddedStatement nextgroup=pdlTwoArgs
syntax keyword tclCommand namespace nextgroup=pdlNamespace
let s:arg = s:gap . '\%({[^{}]*\%({[^{}]*}[^{}]*\)*}\|\[[^][]*\]\|[^{};[:space:]]\+\)'
" Tk's widget regions would consume the rest of e.g. on error {message options}.
let s:body = '\ze' . s:gap . '{\s*#/ contains=TOP,tcltkWidget,tcltkCommand nextgroup=pdlBodyOpen'
execute 'syntax match pdlCondition contained transparent /\%#=2' . s:arg . '\%(' . s:gap . 'then\)\=' . s:body
execute 'syntax match pdlTwoArgs contained transparent /\%#=2' . repeat(s:arg, 2) . s:body
execute 'syntax match pdlForArgs contained transparent /\%#=2' . repeat(s:arg, 3) . s:body
execute 'syntax match pdlNamespace contained transparent /\%#=2' . s:gap . 'eval' . s:arg . s:body
execute 'syntax match pdlHandler transparent containedin=tclEmbeddedStatement /\%#=2}'
      \ . s:gap . '\%(on\|trap\)' . repeat(s:arg, 2) . s:body
unlet s:arg s:body
let s:commentEnd = ' skip=/' . s:unpaired . '$/ end=/$/ contains=tclTodo,@Spell'
" A leading # in a braced data word such as {# ok} is literal.
execute 'syntax region tclComment contained containedin=pdlCatchBody,pdlCommentBody'
      \ . ' start=/\%#=1#\%({\s*#\)\@<=/' . s:commentEnd
execute 'syntax region tclComment containedin=tclEmbeddedStatement start=/^\s*#/ start=/;\s*#/hs=s+1' . s:commentEnd
" Inside a substitution Tcl must see each opening bracket to pair the closing one.
execute 'syntax region tclComment start=/\%#=1\[\%(\\\[\)\@<!\s*#/hs=s+1' . s:commentEnd
execute 'syntax region tclComment contained containedin=tclEmbeddedStatement start=/\%#=1#\%(\[\s*#\)\@<=/' . s:commentEnd
unlet s:commentEnd s:unpaired
" skipwhite plus skipnl can cross a whitespace-only line. A backslash
" escapes just one newline, so require a word on that next physical line.
for [s:continuation, s:target] in [['pdlProcContinue', 'pdlProc'], ['pdlNameContinue', 'pdlOperand'],
      \ ['pdlLevelContinue', 'pdlLevelArg'],
      \ ['pdlPortContinue', 'pdlPortArg'], ['pdlPortDataContinue', 'pdlPortData'],
      \ ['pdlListContinue', 'pdlListArgs'],
      \ ['pdlPrefixContinue', 'pdlPrefixArg'], ['pdlScopeContinue', 'pdlScopeArg'],
      \ ['pdlAfterContinue', 'pdlAfterArg'], ['pdlModeContinue', 'pdlModeArg'],
      \ ['pdlBooleanContinue', 'pdlBooleanArg'],
      \ ['pdlTapContinue', 'pdlTapState'], ['pdlScanContinue', 'pdlScanData']]
  execute 'syntax match ' . s:continuation . ' contained transparent /\\\r\=\ze\n\s*[^ \t\r]/'
        \ . ' contains=tclLineContinue nextgroup=@' . s:target . ' skipwhite skipnl'
endfor
unlet s:continuation s:target
syntax cluster pdlOperand contains=pdlName,pdlNameContinue,pdlValue,pdlGrouped,pdlHashArg
" IEEE 7.6(k). A hash within a command is data even in column one after continuation.
syntax match pdlHashArg contained transparent /#[A-Za-z0-9_.:-]*/ contains=NONE
      \ nextgroup=@pdlOperand skipwhite
" Match the opener only. The contained region owns the closing delimiter
" and all nested text, then nextgroup resumes the outer argument list.
syntax match pdlGrouped contained transparent /{/ contains=pdlMessage nextgroup=@pdlOperand skipwhite
syntax match pdlGrouped contained transparent /\%#=1\s\="/ contains=tclString nextgroup=@pdlOperand skipwhite
syntax match pdlGrouped contained transparent /\[\ze\s*\%([A-Za-z#]\|::\h\|\\\=\r\=\n\)/
      \ contains=tclEmbeddedStatement nextgroup=@pdlOperand skipwhite
syntax match pdlValue contained transparent /\%#=1\d\w*/
      \ contains=pdlNumber,tclNumber nextgroup=@pdlOperand skipwhite
" Generated Tessent paths mix static names with scalars, simple array
" references, dictionary lookups and scope queries. Tcl owns each substitution.
syntax cluster pdlSubstitution contains=tclVarRef,tclEmbeddedStatement,tclNumber,pdlNumber
" Keep :: inside $ns::var, but allow a namespace after a closing delimiter.
let s:separator = '\%(\.\|\w\@1<!::\)'
" A procedure may continue with a separator, a static suffix or another substitution.
let s:more = '\%(' . s:separator . '\|\<\|[$[]\@=\)'
let s:query = '\[' . s:space . '\%(::\)\=\%(dict' . s:gap . 'get\|get_icl_scope\)\>'
      \ . '\%([^][]\|\\\r\=\n\)*\%(\r\=\n\s*\)*\]'
let s:parts = [s:variable, s:query]
for s:part in s:parts
  execute 'syntax match pdlValue contained transparent /\%#=2' . s:part . s:separator . '\=/'
        \ . ' contains=@pdlSubstitution nextgroup=pdlIndex,@pdlOperand skipwhite'
  execute 'syntax match pdlProcPrefix contained transparent /\%#=2' . s:part . s:more . '/'
        \ . ' contains=@pdlSubstitution nextgroup=@pdlProc'
endfor
" Use the NFA engine for long names and formal lists with repeated alternatives.
execute 'syntax match pdlDefinition contained transparent /\%#=2' . s:ws . '*'
      \ . '[A-Za-z$[]\@=\%([A-Za-z0-9_.:]\|' . join(s:parts, '\|') . '\)\+/'
      \ . ' contains=pdlProcedure,pdlValue,pdlProcPrefix,tclLineContinue nextgroup=pdlFormals,pdlBodyOpen'
" A suffix after a Tcl substitution can start with a digit or underscore.
" Define it after pdlValue so an adjacent digit stays part of the name.
let s:word = '\<\%([A-Za-z]\|[]})]\@1<=[0-9_]\)[A-Za-z0-9_.:]*'
execute 'syntax match pdlProcedure contained /\%#=1' . s:word . '\>/ nextgroup=@pdlOperand skipwhite'
" Use the NFA to avoid retrying the remaining path at every namespace boundary.
execute 'syntax match pdlProcedure contained /\%#=2' . s:word . '\ze[$[]/ nextgroup=@pdlProc'
execute 'syntax match pdlName contained /\%#=1' . s:word . '/ nextgroup=pdlIndex,@pdlOperand skipwhite'
unlet s:parts s:part s:separator s:more s:word s:query s:ws
execute 'syntax match pdlLevelOption contained excludenl /\S\@1<!-level' . s:wordEnd . '/'
" Let Tcl finish one word, including grouped text and substitutions. Only a
" port target can introduce a scalar X/Z. A list continues with another item.
for [s:group, s:target] in [['pdlPortTarget', 'pdlPortData'], ['pdlListItem', 'pdlListArgs']]
  execute 'syntax region ' . s:group . ' contained transparent start=/\s\=\%([^]};\\[:space:]]\|\\[^\r]\)/'
        \ . ' skip=/\\[^\r]/ end=/' . s:argumentEnd . '/ contains=@pdlOperand,pdlMessageEscape,pdlWordIndex'
        \ . ' nextgroup=@' . s:target . ' skipwhite'
endfor
unlet s:argumentEnd s:group s:target
execute 'syntax match pdlPortValue contained /[XZ]' . s:wordEnd . '/'
execute 'syntax match pdlPrefixReset contained /\S\@1<!-' . s:wordEnd . '/'
" Keep Shell switches local to their query so -in and -error remain Tcl data elsewhere.
let s:shell = 'error warning info note screen_only abort display config_object output result tee'
      \ . ' partition in in_wrapper in_wrappers silent hierarchical count type filter regexp nocase'
      \ . ' name id file_name time_unit number_format reference_name reference_object'
      \ . ' parent_name parent_object value_id value_as_list is_specified has_inherited_default'
      \ . ' id_count value_count exists root_name root_object leaf_name base_name meta_name meta_object'
      \ . ' meta_id partition_name default_value comment tolower toupper object'
      \ . ' of_module of_modules parent_of_instances below_instances of_instances of_pins'
      \ . ' parameterized_views_of_modules from_object_name from_object_names language remove_escaping'
      \ . ' overridden source source_type freq_multiplier freq_divider period traversed_pins error_list'
      \ . ' icl top_config_dictionary created_from_tcd created_from_icl'
      \ . ' timeplate_name tester_period cycles tck_ratio initial_ireset active_scan_interfaces'
      \ . ' network_end_state tap_start_state tap_end_state saved design_name mode_name pattern_id'
      \ . ' begin_pattern end_pattern sim_monitor warmup_pattern_cnt scan_unload_values diag_mode'
execute 'syntax match pdlShellOption contained excludenl /\%#=1\S\@1<!-\%('
      \ . join(split(s:shell), '\|') . '\)' . s:wordEnd . '/'
unlet s:shell
" IEEE 7.7 vector_id has one or two indices. Tcl may escape literal brackets.
" Testing the word boundary at $ must not extend a port or list argument.
let s:index = '\%(\d\+\|0[xX][0-9a-fA-FxX]\+\|0[bB][01xX]\+\|\%(0[bBxX]\)\=' . s:variable . '\)'
let s:range = s:index . '\%(:' . s:index . '\)\='
for [s:open, s:close] in [['\[', '\]'], ['(', ')'], ['\\\[', '\\\=\]']]
  let s:vector = '\%#=2' . s:open . s:range . s:close
  execute 'syntax match pdlIndex contained transparent excludenl /' . s:vector . s:wordEnd
        \ . '/ contains=tclNumber,pdlNumber,tclVarRef nextgroup=@pdlOperand skipwhite'
  " Only a complete index can hide ] inside a word such as arr[0].pin.
  " The bracket in [list arr].pin belongs to the Tcl substitution.
  if s:open !=# '('
    execute 'syntax match pdlWordIndex contained transparent /' . s:vector
          \ . '/ contains=tclNumber,pdlNumber,tclVarRef'
  endif
endfor
unlet s:index s:range s:open s:close s:vector
syntax keyword pdlConstant STD_1687_2014 containedin=tclEmbeddedStatement
syntax match pdlNumber /\%#=1\<0[xX][0-9a-fA-FxX]\+\>/ containedin=tclEmbeddedStatement
" Tessent port vectors also use z for high impedance.
syntax match pdlNumber /\%#=1\<0[bB][01xXzZ]\+\>/ containedin=tclEmbeddedStatement
" Leave computed digits to Tcl, including global commands like [::format].
syntax match pdlNumber contained /\%#=1\<0[bBxX]\ze\%(\$\%(\h\|{\|::\)\|\[\s*\%(\h\|::\h\|\\\=\r\=\n\)\)/ nextgroup=tclEmbeddedStatement
" IEEE 7.7 uses e-. Tessent iRunLoop also uses E+ and E-.
let s:time = '\d\+\%(\.\d\+\%([eE][+-]\d\+\)\=\)\='
let s:unit = '[afpnum]\=s'
execute 'syntax match pdlNumber /\%#=1\<' . s:time . s:unit . '\>/ containedin=tclEmbeddedStatement'
" Scan for a dash once, then let the matching option select its argument.
" Outside get_icl_scope, consume its switches as data so iCall and iPrefix
" cannot start a command in the middle of a word.
let s:scopeOption = 'i\%([Cc]all\|Prefix\)'
execute 'syntax match pdlOption contained /\S\@1<!-' . s:scopeOption . s:wordEnd . '/'
execute 'syntax match pdlSwitch transparent /\%#=1-' . s:scopeOption . '\>\|\ze-\a/ contains=NONE'
      \ . ' nextgroup=pdlOption containedin=tclEmbeddedStatement'
unlet s:scopeOption
let s:option = 'syntax match pdlOption contained excludenl /\%#=1\S\@1<!-'
let s:optionEnd = s:wordEnd . '/'
execute s:option . s:tag . '/'
execute s:option . '\%(iProcNameSpace\|ir\|chain\|source\|sck\)' . s:optionEnd
      \ . ' nextgroup=@pdlOperand skipwhite'
let s:options = 'version sync si so stable'
      \ . ' together freqMultiplier freqDivider tck time begin end'
      \ . ' bin hex dec clear quit LastWrittenValue LastReadValue LastMiscompareValue'
let s:tessent = 'end_in_pause persistent skip_model_state_simulation error_on_conflict release not_persistent'
execute s:option . '\%(' . join(split(s:options . ' ' . s:tessent), '\|') . '\)' . s:optionEnd
unlet s:options s:tessent

" Tessent iClockOverride permits a separate unit. As in pdlGrouped, let
" Tcl consume a bracketed or quoted value before looking for the next word.
execute s:option . 'period' . s:optionEnd . ' nextgroup=pdlPeriod'
execute 'syntax match pdlPeriod contained transparent /\%#=2' . s:gap
      \ . '\%(["[]\|\%(' . s:time . '\|{' . s:time . '}\|' . s:variable . '\)' . s:wordEnd . '\)'
      \ . '/ contains=tclNumber,tclVarRef,tclString,tclEmbeddedStatement,tclLineContinue nextgroup=pdlPeriodGap'
execute 'syntax match pdlPeriodGap contained transparent /\%#=2' . s:gap
      \ . '/ contains=tclLineContinue nextgroup=pdlTimeUnit'
execute 'syntax match pdlTimeUnit contained /' . s:unit . s:wordEnd . '/'
unlet s:time s:unit s:variable s:gap

" Tcl omits booleans inside command substitutions. Only iWrite adds auto.
execute s:option . '\%(capture\|update\|broadcast\)' . s:optionEnd . ' nextgroup=@pdlBooleanArg skipwhite'
syntax cluster pdlBooleanArg contains=tclBoolean,tclString,pdlBooleanContinue
execute s:option . 'ignore_when_value_already_present' . s:optionEnd . ' nextgroup=@pdlModeArg skipwhite'
syntax cluster pdlModeArg contains=pdlWriteMode,tclBoolean,tclString,pdlModeContinue
execute 'syntax match pdlWriteMode contained /auto' . s:wordEnd . '/'

" Tessent iForcePort and iComparePort accept a state pair or a Tcl list
" of pairs. Leave quoted and computed values to the Tcl runtime.
execute s:option . 'after' . s:optionEnd . ' nextgroup=@pdlAfterArg skipwhite'
syntax cluster pdlAfterArg contains=pdlTransition,pdlTransitionList,tclString,pdlAfterContinue
let s:state = '\%(RESET\|IDLE\|[DI]R\%(SELECT\|CAPTURE\|SHIFT\|EXIT[12]\|PAUSE\|UPDATE\)\)'
let s:pair = s:state . ':' . s:state
execute 'syntax match pdlTransition contained /' . s:pair . s:wordEnd . '/'
execute 'syntax match pdlTransitionList contained transparent /\%#=2{' . s:space . s:pair
      \ . '\%(' . s:listSpace . '\+' . s:pair . '\)*' . s:space . '}' . s:wordEnd
      \ . '/ contains=pdlTransition,tclLineContinue'
unlet s:state s:pair s:listSpace

" A Tcl list or dictionary can contain -si or -so as data. Only the
" current iScan command can introduce a grouped vector. Use excludenl
" on options and vectors so a word ending at $ cannot extend the command.
syntax keyword pdlCommand iScan contained nextgroup=@pdlOperand skipwhite
execute 'syntax region pdlScanArgs transparent containedin=tclEmbeddedStatement start=/\<iScan\>/'
      \ . s:commandEnd . ' contains=pdlCommand,pdlSwitch,pdlScanSwitch,pdlMessageEscape,tclString,tclNumber,'
      \ . 'tclVarRef,tclLineContinue,tclEmbeddedStatement'
unlet s:commandEnd
syntax cluster pdlScanData contains=pdlNumber,tclString,tclEmbeddedStatement,pdlScanContinue
execute 'syntax match pdlScanSwitch contained transparent excludenl /\S\@1<!-s[io]' . s:optionEnd
      \ . ' contains=pdlOption nextgroup=@pdlScanData skipwhite'
unlet s:option s:optionEnd s:tag
" Tessent also groups decimal digits. Each form needs at least one digit.
let s:scan = s:space . '\%(0[bB]' . s:space . '[01xX]\%([01xX \t]\|' . s:lineBreak . '\)*'
      \ . '\|0[xX]' . s:space . '[0-9a-fA-FxX]\%([0-9a-fA-FxX \t]\|' . s:lineBreak . '\)*'
      \ . '\|\d\%([0-9 \t]\|' . s:lineBreak . '\)*\)'
" Avoid a backtracking record per scan bit, even with regexpengine=1.
execute 'syntax match pdlNumber contained excludenl /\%#=2{' . s:scan . '}' . s:wordEnd . '/'
" An unfinished quoted vector should not turn the next PDL command into text.
execute 'syntax match pdlNumber contained /\%#=2"' . s:scan . '\ze\r\=\n\s*i[A-Z]/'
" Otherwise the existing Tcl string region handles complete quoted vectors.
if get(g:, 'icl_pdl_modern_syntax_groups', 0)
  execute 'syntax match pdlNumber contained excludenl /\%#=2"' . s:scan . '"' . s:wordEnd . '/'
endif
unlet s:space s:scan s:lineBreak s:wordEnd
" Scan vectors and literal messages can span arbitrarily many lines.
syntax sync fromstart

highlight default link pdlCommand Statement
highlight default link pdlName Identifier
highlight default link pdlProcedure Function
highlight default link pdlConstant Constant
highlight default link pdlPrefixReset pdlConstant
highlight default link pdlNumber Number
highlight default link pdlPortValue pdlNumber
highlight default link pdlTimeUnit pdlNumber
highlight default link pdlWriteMode pdlConstant
highlight default link pdlTransition pdlConstant
highlight default link pdlOption PreProc
highlight default link pdlLevelOption pdlOption
highlight default link pdlShellOption pdlOption
highlight default link pdlMessage tclString
highlight default link pdlBareMessage pdlMessage
highlight default link pdlQuotedDefault tclString
let b:current_syntax = 'pdl'
let &cpo = s:save_cpo
unlet s:save_cpo
