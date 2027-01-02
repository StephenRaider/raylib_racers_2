# 19 others then Franz in slot 20
A=""
i=0
for r in johnfwan racingline johnfwank spongebob racingline johnfwan racingline johnfwank spongebob racingline johnfwan racingline johnfwank spongebob racingline johnfwan racingline spongebob racingline; do
  i=$((i+1)); A="$A --car $r --name ${r}_$i"
done
A="$A --car franzhermann --name Franz"
echo $A
