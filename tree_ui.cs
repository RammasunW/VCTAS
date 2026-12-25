using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Diagnostics;
using System.Windows.Forms;
using System.Text;
using System.Web.Script.Serialization;

internal sealed partial class RecordingLauncher
{
    readonly Button findVehicle=new Button();
    void VehicleSearch()
    {
        var take=selected;
        if(launching || take==null || !take.CanRetake)return;
        if(installs.MissingFile(L,OptionalPatches)!=null && !ConfigureInstalls(true))return;
        string gameDir=installs.GameDirectoryFor(take.IsIntl);
        if(String.IsNullOrWhiteSpace(gameDir)){ShowProblem(L("Set the matching game folder in Setup.","请在“设置”中指定对应的游戏文件夹。"));return;}
        var ide=Path.Combine(gameDir,@"data\default.ide");
        if(!File.Exists(ide)){ShowProblem(ide);return;}
        using(var d=new Form{Text=L("Find a traffic vehicle","搜索交通载具"),BackColor=Background,ForeColor=Ink,Font=Font,
            StartPosition=FormStartPosition.CenterParent,ClientSize=new Size(560,504),FormBorderStyle=FormBorderStyle.FixedDialog,
            MinimizeBox=false,MaximizeBox=false,AutoScroll=true})
        {
            var grid=new TableLayoutPanel{Dock=DockStyle.Top,AutoSize=true,ColumnCount=2,Padding=new Padding(15)};
            grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,46));
            grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,54));
            d.Controls.Add(grid);
            Action<Control> wide=c=>{grid.Controls.Add(c);grid.SetColumnSpan(c,2);};
            Func<string,Label> lab=t=>new Label{Text=t,AutoSize=true,MaximumSize=new Size(510,0),Margin=new Padding(4,6,4,6)};
            wide(lab(take.Name+"  ·  "+TakeText(take)+"  ·  "+take.Frames));
            var models=new ComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Dock=DockStyle.Fill,Sorted=true};
            foreach(string line in File.ReadLines(ide)){
                var v=line.Split(',').Select(x=>x.Trim()).ToArray();int id;
                if(v.Length<9||!Int32.TryParse(v[0],out id)||id<130||id>236||
                    !(v[3]=="bike"||v[3]=="car")||v[7]=="ignore"||v[8]=="0")continue;
                models.Items.Add(v[1].ToUpperInvariant()+"   #"+id);
            }
            if(models.Items.Count==0){ShowProblem(L("No traffic models found.","没有找到交通车型。"));return;}
            models.SelectedIndex=Math.Max(0,models.FindString("PCJ600"));
            grid.Controls.Add(lab(L("Vehicle model","载具型号")));grid.Controls.Add(models);
            int max=Math.Min(99999,take.Frames);
            int begin=Math.Max(2,Math.Min(max-2,frame.Value>0 && frame.Value<max?(int)frame.Value:Math.Max(2,max-140)));
            Func<int,NumericUpDown> num=x=>new NumericUpDown{Minimum=2,Maximum=max,Value=Math.Min(max,x),Width=104};
            var start=num(begin);var end=num(Math.Min(max-1,begin+60));var lo=num(begin);var hi=num(Math.Min(max,begin+90));
            Action<string,Control,Control> range=(t,a,b)=>{
                grid.Controls.Add(lab(t));var pair=Buttons();pair.Controls.Add(a);pair.Controls.Add(lab("–"));pair.Controls.Add(b);grid.Controls.Add(pair);
            };
            range(L("Camera input frames","调整镜头的帧范围"),start,end);
            range(L("Accept spawns in frames","允许刷车的帧范围"),lo,hi);
            var intensity=new ComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Dock=DockStyle.Fill};
            intensity.Items.AddRange(new object[]{L("Quick · 25","快速 · 25"),L("Standard · 100","标准 · 100"),L("Deep · 500","深入 · 500"),L("Extended · 2000","扩展 · 2000")});
            intensity.SelectedIndex=1;
            grid.Controls.Add(lab(L("Trial limit","尝试次数上限")));grid.Controls.Add(intensity);
            var levels=new ComboBox{DropDownStyle=ComboBoxStyle.DropDownList,Dock=DockStyle.Fill};
            levels.Items.AddRange(new object[]{"1","2","3","4"});levels.SelectedIndex=1;
            grid.Controls.Add(lab(L("Max camera gestures per trial","每次尝试的镜头操作上限")));grid.Controls.Add(levels);
            var car=new CheckBox{AutoSize=true,Text=L("Driving during input range (MMB only)","调整镜头时正在驾驶（仅中键回头）")};
            var toward=new CheckBox{AutoSize=true,Text=L("Only vehicles moving toward Tommy","仅接受朝汤米驶来的载具")};
            wide(car);wide(toward);
            wide(lab(L("On foot, try looking back and vertical mouse changes. Keep the recorded path until the spawn. Use a windowed game and the default middle-button binding.",
                "步行时尝试回头和上下移动鼠标，刷车前保持原路线。请使用窗口模式及默认鼠标中键回头键位。")));
            wide(lab(L("Search stops at the first new match. Verification starts a second game. Keep focus at each startup. The original take stays unchanged.",
                "找到首个新刷出的目标后，自动重启游戏验证。每次启动时请保持焦点。原录像不会被修改。")));
            var info=lab(L("Ready. Close Vice City before starting.","就绪。开始前请关闭游戏。"));info.ForeColor=Accent;wide(info);
            var bar=new ProgressBar{Dock=DockStyle.Top,Height=12};wide(bar);
            var go=new Button();var close=new Button();var buttons=Buttons();
            string current="",winner="";int hit=0;bool busy=false,cancel=false;
            ConfigureButton(close,L("Close","关闭"),105,delegate{
                if(!busy){d.Close();return;}
                cancel=true;
                if(current!="")File.WriteAllText(Path.Combine(current,"search.cancel"),"stop");
                info.Text=L("Stopping after startup…","正在停止…");
            });
            d.FormClosing+=(o,e)=>{if(busy)e.Cancel=true;};
            ConfigureButton(go,L("Start search","开始搜索"),155,async delegate{
                int first=(int)start.Value,last=(int)end.Value,from=(int)lo.Value,to=(int)hi.Value;
                if(last<first||last>=to||from<first||from>to||Math.Min(max,to+10)-first>=1000||toward.Checked&&to+10>max){
                    info.Text=L("Start inputs before the spawn window ends. Keep the total within 1,000 frames, including 10 frames after spawn for direction.",
                        "输入结束帧须早于刷车结束帧。搜索总长不超过 1000 帧，判断方向需额外 10 帧。");return;
                }
                string item=models.Text;
                var job=new {budget=new[]{25,100,500,2000}[intensity.SelectedIndex],depth=levels.SelectedIndex+1,movie=take.MoviePath,game=gameDir,provider=installs.SavestateDirectory,
                    model=Int32.Parse(item.Split('#')[1]),start=first,end=last,lo=from,hi=to,car=car.Checked,toward=toward.Checked,
                    settings=allowSettings.Checked,fade=hideFade.Checked};
                string script=Path.GetFullPath(Path.Combine(build,"..","tree-search.ps1"));
                var ps=new ProcessStartInfo(Path.Combine(Environment.SystemDirectory,@"WindowsPowerShell\v1.0\powershell.exe"),
                    "-NoLogo -NoProfile -NonInteractive -File "+Quote(script)){
                    WorkingDirectory=Path.GetDirectoryName(script),UseShellExecute=false,CreateNoWindow=true,
                    RedirectStandardOutput=true,RedirectStandardError=true,StandardOutputEncoding=Encoding.UTF8,StandardErrorEncoding=Encoding.UTF8};
                ps.EnvironmentVariables["VCTAS_SEARCH_JOB"]=new JavaScriptSerializer().Serialize(job);
                ConfigureGameDpi(ps);
                current=winner="";hit=0;cancel=false;busy=true;bar.Value=0;
                foreach(Control c in grid.Controls)if(c!=buttons && c!=info && c!=bar)c.Enabled=false;
                go.Enabled=false;close.Text=L("Stop","停止");info.Text=L("Preparing replay…","正在准备回放…");
                try{
                    using(var proc=Process.Start(ps)){
                        var errors=proc.StandardError.ReadToEndAsync();
                        string line;
                        while((line=await proc.StandardOutput.ReadLineAsync())!=null){
                            var parts=line.Split(new[]{' '},6);
                            if(line.StartsWith("RUN ")){
                                current=line.Substring(4);
                                if(cancel)File.WriteAllText(Path.Combine(current,"search.cancel"),"stop");
                            }
                            if(line.StartsWith("TOTAL "))bar.Maximum=Int32.Parse(parts[1]);
                            if(line.StartsWith("TRIAL ")||line.StartsWith("STATS ")){
                                bar.Value=Math.Min(bar.Maximum,Int32.Parse(parts[1]));
                                info.Text=L("Testing inputs ","正在测试 ")+bar.Value+" / "+bar.Maximum+L(" · Duplicate outcomes "," · 重复结果 ")+parts[2];
                            }
                            if(line.StartsWith("VERIFY "))info.Text=L("Verifying from frame 0. Focus the game at startup.","正在从第 0 帧验证。启动时请保持游戏焦点。");
                            if(line.StartsWith("WIN ")){winner=parts[5];hit=Int32.Parse(parts[1]);}
                            if(line.StartsWith("Background verification ready"))info.Text=L("Background replay ready. You can switch windows.","后台回放已就绪，可以切换窗口。");
                        }
                        string error=await errors;proc.WaitForExit();
                        if(proc.ExitCode!=0)throw new Exception(error+"\n"+current);
                    }
                    if(winner!=""){bar.Value=bar.Maximum;}
                    else{info.Text+=L(" · No match. Try earlier frames."," · 未找到目标，请尝试更早的帧。");}
                }catch(Exception ex){
                    info.Text=cancel?L("Stopped.","已停止。"):L("Search failed.","搜索失败。");
                    if(!cancel||!ex.Message.Contains("Search cancelled"))ShowProblem(ex.Message);
                    winner="";
                }finally{
                    busy=false;foreach(Control c in grid.Controls)c.Enabled=true;
                    go.Enabled=true;close.Text=L("Close","关闭");
                    if(winner!="")d.Close();
                }
            },true);
            buttons.Controls.AddRange(new Control[]{go,close});wide(buttons);
            d.Shown+=delegate{d.ClientSize=new Size(d.ClientSize.Width,Math.Min(Screen.FromControl(d).WorkingArea.Height-100,grid.PreferredSize.Height+20));};
            d.AutoScaleDimensions=new SizeF(96,96);d.AutoScaleMode=AutoScaleMode.Dpi;
            d.ShowDialog(this);
            if(winner=="")return;
            filter.Clear();RefreshLibrary();
            foreach(ListViewItem row in library.Items)if(String.Equals(((Recording)row.Tag).Folder,winner,StringComparison.OrdinalIgnoreCase)){
                row.Selected=true;row.Focused=true;row.EnsureVisible();break;
            }
            mode.SelectedIndex=(int)LaunchMode.Retake;frame.Value=Math.Min(frame.Maximum,hit);
            status.Text=L("Verified spawn at frame ","已验证刷车帧 ")+hit+L(". Ready to retake.","。可以从此处重录。");
        }
    }
}
